package net.ovson.api.net;

import net.ovson.api.internal.Mc;
import net.ovson.api.internal.Owned;

import javax.net.ssl.SSLParameters;
import javax.net.ssl.SSLSocket;
import javax.net.ssl.SSLSocketFactory;
import java.io.BufferedInputStream;
import java.io.BufferedOutputStream;
import java.io.ByteArrayOutputStream;
import java.io.DataInputStream;
import java.io.EOFException;
import java.io.IOException;
import java.io.OutputStream;
import java.net.InetSocketAddress;
import java.net.Socket;
import java.net.SocketTimeoutException;
import java.net.URI;
import java.nio.ByteBuffer;
import java.nio.charset.CodingErrorAction;
import java.nio.charset.StandardCharsets;
import java.security.MessageDigest;
import java.security.SecureRandom;
import java.util.Base64;
import java.util.LinkedHashMap;
import java.util.Locale;
import java.util.Map;
import java.util.concurrent.CountDownLatch;
import java.util.concurrent.LinkedBlockingQueue;
import java.util.concurrent.TimeUnit;

/**
 * A WebSocket connection ({@code ws://} or {@code wss://}):
 *
 * <pre>
 * WebSocketClient ws = new WebSocketClient("wss://example.com/live") {
 *     public void onOpen() { send("hello"); }
 *     public void onMessage(String message) { ... }
 *     public void onClose() {}
 *     public void onError(Exception e) {}
 * };
 * ws.connect();
 * </pre>
 *
 * All callbacks run on a background thread of the connection; use
 * {@link net.ovson.api.util.Async#runOnMainThread} to change the game. After
 * {@link #connect}, {@link #onClose} always comes last, also when connecting
 * failed ({@link #onError} comes before it then). You may connect again after
 * that. The connection is closed when the plugin is turned off.
 */
public abstract class WebSocketClient {
    private static final int CONNECT_TIMEOUT_MS = 10000;
    /** Silence before a ping is sent, and then before the connection counts as lost. */
    private static final int IDLE_MS = 30000;
    private static final int MAX_MESSAGE = 16 * 1024 * 1024;
    private static final SecureRandom RANDOM = new SecureRandom();
    private static final int TEXT = 1, BINARY = 2, CLOSE = 8, PING = 9, PONG = 10;

    protected String url;
    /** Use {@link #isConnected}. */
    protected volatile boolean connected;

    private final Map<String, String> headers = new LinkedHashMap<>();
    private volatile Connection current;
    private volatile int closeCode;
    private volatile String closeReason = "";

    public WebSocketClient(String url) {
        this.url = url;
    }

    public abstract void onOpen();
    public abstract void onMessage(String message);
    public abstract void onClose();
    public abstract void onError(Exception e);

    /** A binary message. Since API 1.4. */
    public void onMessage(byte[] data) {}

    /** Sent with the request to connect, e.g. "Authorization". Since API 1.4. */
    public WebSocketClient setHeader(String name, String value) {
        if ((name + value).matches("(?s).*[\\r\\n].*")) throw new IllegalArgumentException("line break in a header");
        synchronized (headers) {
            headers.put(name, value);
        }
        return this;
    }

    /** Connects in the background; does nothing when it is already connecting or connected. */
    public synchronized void connect() {
        if (current != null) return;
        Connection c = new Connection(Owned.ownerOf(this));
        if (!Owned.add(c.owner, c, () -> c.close(1001, ""))) return;
        current = c;
        closeCode = 0;
        closeReason = "";
        Thread t = new Thread(c, "OVson-WebSocket");
        t.setDaemon(true);
        t.start();
    }

    /** Sends a text message; can be called from any thread and does not wait. Ignored while not connected. */
    public void send(String message) {
        if (message != null) send(TEXT, message.getBytes(StandardCharsets.UTF_8));
    }

    /** Sends a binary message. Since API 1.4. */
    public void send(byte[] data) {
        if (data != null) send(BINARY, data.clone());
    }

    private void send(int type, byte[] data) {
        Connection c = current;
        if (c != null && connected) c.queue(type, data);
    }

    public void close() {
        Connection c = current;
        if (c != null) c.close(1000, "");
    }

    public boolean isConnected() {
        return connected;
    }

    /** Why the connection ended: the server's code (1000 = normal), 1006 when it was lost, 0 before that. Since API 1.4. */
    public int getCloseCode() {
        return closeCode;
    }

    /** The server's reason, often "". Since API 1.4. */
    public String getCloseReason() {
        return closeReason;
    }

    // --------------------------------------------------------------- protocol

    private static final class Frame {
        final int type;
        final byte[] data;

        Frame(int type, byte[] data) {
            this.type = type;
            this.data = data;
        }
    }

    private final class Connection implements Runnable {
        final ClassLoader owner;
        private final LinkedBlockingQueue<Frame> out = new LinkedBlockingQueue<>();
        private volatile Socket socket;
        private volatile boolean closing;

        Connection(ClassLoader owner) {
            this.owner = owner;
        }

        void queue(int type, byte[] data) {
            out.add(new Frame(type, data));
        }

        /** Says goodbye; the server's answer, or 3 seconds without one, ends the connection. */
        void close(int code, String reason) {
            synchronized (this) {
                if (closing) return;
                closing = true;
            }
            if (!connected) {
                shut();
                return;
            }
            byte[] r = reason.getBytes(StandardCharsets.UTF_8);
            queue(CLOSE, ByteBuffer.allocate(2 + r.length).putShort((short) code).put(r).array());
        }

        private void shut() {
            Socket s = socket;
            try {
                if (s != null) s.close();
            } catch (IOException ignored) {}
        }

        @Override
        public void run() {
            Thread writer = null;
            int code = 1006;
            try {
                DataInputStream in = open();
                writer = new Thread(this::write, "OVson-WebSocket-send");
                writer.setDaemon(true);
                connected = true;
                writer.start();
                call(WebSocketClient.this::onOpen);
                code = read(in);
            } catch (Exception e) {
                // an answer that never comes after our own close() is no error
                if (!closing) call(() -> onError(e));
                else if (connected) code = 1000;
            } finally {
                connected = false;
                queue(-1, null);  // ends the writer
                shut();
                closeCode = code;
                synchronized (WebSocketClient.this) {
                    current = null;
                }
                ended.countDown();
                Owned.remove(owner, this);
                call(WebSocketClient.this::onClose);
            }
        }

        private void call(Runnable callback) {
            try {
                callback.run();
            } catch (Throwable t) {
                Mc.debug("WebSocket callback of " + net.ovson.api.PluginManager.nameOf(owner) + " threw " + t);
            }
        }

        private DataInputStream open() throws Exception {
            URI u = new URI(url.trim());
            boolean tls = "wss".equalsIgnoreCase(u.getScheme());
            if (!tls && !"ws".equalsIgnoreCase(u.getScheme())) throw new IOException("not a ws:// or wss:// address: " + url);
            if (u.getHost() == null) throw new IOException("no host in " + url);
            int port = u.getPort() >= 0 ? u.getPort() : tls ? 443 : 80;
            String host = u.getHost().replaceAll("^\\[|]$", "");
            Socket s = new Socket();
            socket = s;
            if (closing) throw new IOException("closed");
            s.connect(new InetSocketAddress(host, port), CONNECT_TIMEOUT_MS);
            s.setTcpNoDelay(true);
            s.setSoTimeout(CONNECT_TIMEOUT_MS);
            if (tls) {
                SSLSocket ssl = (SSLSocket) ((SSLSocketFactory) SSLSocketFactory.getDefault()).createSocket(s, host, port, true);
                SSLParameters p = ssl.getSSLParameters();
                p.setEndpointIdentificationAlgorithm("HTTPS");  // the certificate must be this host's
                ssl.setSSLParameters(p);
                ssl.startHandshake();
                socket = s = ssl;
            }
            byte[] nonce = new byte[16];
            RANDOM.nextBytes(nonce);
            String key = Base64.getEncoder().encodeToString(nonce);
            String path = u.getRawPath() == null || u.getRawPath().isEmpty() ? "/" : u.getRawPath();
            StringBuilder req = new StringBuilder("GET " + path + (u.getRawQuery() == null ? "" : "?" + u.getRawQuery()) + " HTTP/1.1\r\n"
                    + "Host: " + u.getHost() + (u.getPort() >= 0 ? ":" + port : "") + "\r\n"
                    + "Upgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Version: 13\r\nSec-WebSocket-Key: " + key + "\r\n");
            synchronized (headers) {
                for (Map.Entry<String, String> h : headers.entrySet())
                    req.append(h.getKey()).append(": ").append(h.getValue()).append("\r\n");
            }
            s.getOutputStream().write(req.append("\r\n").toString().getBytes(StandardCharsets.UTF_8));
            s.getOutputStream().flush();

            DataInputStream in = new DataInputStream(new BufferedInputStream(s.getInputStream()));
            String status = line(in);
            Map<String, String> answer = new LinkedHashMap<>();
            for (String l; !(l = line(in)).isEmpty(); ) {
                int i = l.indexOf(':');
                if (i > 0) answer.put(l.substring(0, i).trim().toLowerCase(Locale.ROOT), l.substring(i + 1).trim());
                if (answer.size() > 200) throw new IOException("too many headers");
            }
            if (!status.matches("HTTP/1\\.1 101(\\s.*)?")) throw new IOException("the server refused: " + status);
            String accept = Base64.getEncoder().encodeToString(MessageDigest.getInstance("SHA-1")
                    .digest((key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11").getBytes(StandardCharsets.US_ASCII)));
            if (!accept.equals(answer.get("sec-websocket-accept"))) throw new IOException("not a WebSocket server");
            s.setSoTimeout(IDLE_MS);
            return in;
        }

        private String line(DataInputStream in) throws IOException {
            ByteArrayOutputStream b = new ByteArrayOutputStream();
            for (int c; (c = in.readUnsignedByte()) != '\n'; ) {
                if (c != '\r') b.write(c);
                if (b.size() > 16384) throw new IOException("header too long");
            }
            return new String(b.toByteArray(), StandardCharsets.ISO_8859_1);
        }

        /** Until the connection ends; returns the close code. */
        private int read(DataInputStream in) throws IOException {
            ByteArrayOutputStream message = new ByteArrayOutputStream();
            int type = 0;
            while (true) {
                int b0 = first(in), b1 = in.readUnsignedByte();
                boolean last = (b0 & 0x80) != 0;
                int op = b0 & 15;
                long length = b1 & 127;
                if (length == 126) length = in.readUnsignedShort();
                else if (length == 127) length = in.readLong();
                if ((b0 & 0x70) != 0 || (b1 & 0x80) != 0 || op >= 8 && (!last || length > 125))
                    throw new IOException("broken data from the server");
                if (length < 0 || length + message.size() > MAX_MESSAGE) throw new IOException("message too large");
                byte[] data = new byte[(int) length];
                in.readFully(data);
                switch (op) {
                    case 0:
                        if (type == 0) throw new IOException("broken data from the server");
                        break;
                    case TEXT:
                    case BINARY:
                        if (type != 0) throw new IOException("broken data from the server");
                        type = op;
                        break;
                    case CLOSE:
                        closeReason = data.length > 2 ? text(data, 2) : "";
                        boolean answer;
                        synchronized (this) {
                            answer = !closing;
                            closing = true;
                        }
                        if (answer) {
                            queue(CLOSE, data.length >= 2 ? new byte[]{data[0], data[1]} : data);
                            queue(-1, null);
                            flushed();
                        }
                        return data.length >= 2 ? (data[0] & 255) << 8 | data[1] & 255 : 1005;
                    case PING:
                        queue(PONG, data);
                        continue;
                    case PONG:
                        continue;
                    default:
                        throw new IOException("broken data from the server");
                }
                message.write(data);
                if (!last) continue;
                byte[] whole = message.toByteArray();
                message.reset();
                if (type == TEXT) {
                    String s = text(whole, 0);
                    call(() -> onMessage(s));
                } else {
                    call(() -> onMessage(whole));
                }
                type = 0;
            }
        }

        /** The first byte of a frame; pings after a while of silence. */
        private int first(DataInputStream in) throws IOException {
            try {
                return in.readUnsignedByte();
            } catch (SocketTimeoutException e) {
                if (closing) throw e;
                queue(PING, new byte[0]);
                try {
                    return in.readUnsignedByte();
                } catch (SocketTimeoutException lost) {
                    throw new IOException("the server does not answer any more");
                }
            }
        }

        private String text(byte[] data, int from) throws IOException {
            return StandardCharsets.UTF_8.newDecoder().onMalformedInput(CodingErrorAction.REPORT)
                    .decode(ByteBuffer.wrap(data, from, data.length - from)).toString();
        }

        private final CountDownLatch written = new CountDownLatch(1), ended = new CountDownLatch(1);

        private void flushed() {
            try {
                written.await(1, TimeUnit.SECONDS);
            } catch (InterruptedException e) {
                Thread.currentThread().interrupt();
            }
        }

        private void write() {
            try {
                OutputStream o = new BufferedOutputStream(socket.getOutputStream());
                while (true) {
                    Frame f = out.take();
                    if (f.type < 0) break;
                    int n = f.data.length;
                    o.write(0x80 | f.type);
                    if (n < 126) {
                        o.write(0x80 | n);
                    } else if (n < 65536) {
                        o.write(0x80 | 126);
                        o.write(n >> 8);
                        o.write(n);
                    } else {
                        o.write(0x80 | 127);
                        o.write(ByteBuffer.allocate(8).putLong(n).array());
                    }
                    byte[] mask = new byte[4];
                    RANDOM.nextBytes(mask);
                    o.write(mask);
                    for (int i = 0; i < n; i++) f.data[i] ^= mask[i & 3];
                    o.write(f.data);
                    if (out.isEmpty()) o.flush();
                    if (f.type == CLOSE) {
                        o.flush();
                        written.countDown();
                        ended.await(3, TimeUnit.SECONDS);
                        shut();
                        break;
                    }
                }
            } catch (Exception e) {
                shut();  // the reader reports it
            } finally {
                written.countDown();
            }
        }
    }
}

package net.ovson.api.media;

import javax.sound.sampled.AudioInputStream;
import javax.sound.sampled.AudioSystem;
import javax.sound.sampled.Clip;
import javax.sound.sampled.FloatControl;
import javax.sound.sampled.LineEvent;
import java.io.BufferedInputStream;
import java.io.ByteArrayInputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.InputStream;

/** Sound files outside Minecraft's sound system, and the Windows clipboard. */
public class AudioAPI {
    /**
     * Plays a WAV/AIFF/AU file (not MP3/OGG) at volume 0..1, asynchronously.
     * For Minecraft's own sounds use WorldAPI.playSound.
     */
    public static void playSoundFile(String filePath, float volume) {
        if (filePath == null) return;
        try {
            play(new BufferedInputStream(new FileInputStream(new File(filePath))), volume);
        } catch (Exception e) {
            System.err.println("[OVsonAPI] playSoundFile failed: " + e);
        }
    }

    /** Same as playSoundFile for sound bytes, e.g. a WAV inside your plugin jar. */
    public static void playSoundBytes(byte[] data, float volume) {
        if (data == null) return;
        try {
            play(new ByteArrayInputStream(data), volume);
        } catch (Exception e) {
            System.err.println("[OVsonAPI] playSoundBytes failed: " + e);
        }
    }

    private static void play(InputStream in, float volume) throws Exception {
        AudioInputStream audio = AudioSystem.getAudioInputStream(in);
        Clip clip = AudioSystem.getClip();
        clip.open(audio);
        if (clip.isControlSupported(FloatControl.Type.MASTER_GAIN)) {
            FloatControl gain = (FloatControl) clip.getControl(FloatControl.Type.MASTER_GAIN);
            float v = Math.max(0.0001f, Math.min(1.0f, volume));
            float db = (float) (20.0 * Math.log10(v));
            gain.setValue(Math.max(gain.getMinimum(), Math.min(gain.getMaximum(), db)));
        }
        clip.addLineListener(ev -> {
            if (ev.getType() == LineEvent.Type.STOP) clip.close();
        });
        clip.start();
    }

    /** Text on the Windows clipboard ("" when none). */
    public static native String getClipboard();

    public static native void setClipboard(String text);
}

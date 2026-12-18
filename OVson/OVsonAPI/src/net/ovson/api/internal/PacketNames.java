package net.ovson.api.internal;

/** Readable (MCP) names for packet, screen and other Minecraft classes on any client. */
public final class PacketNames {
    private PacketNames() {}

    /** MCP class name (dots) of a runtime class, or null if unknown. */
    public static String mcpClassName(Class<?> c) {
        return c == null ? null : Mc.mcpName(c.getName());
    }

    /** Simple MCP name ("GuiChest", "TileEntityChest"), or the runtime simple name when unknown. */
    public static String simpleName(Class<?> c) {
        if (c == null) return "";
        String mcp = mcpClassName(c);
        if (mcp == null) return c.getSimpleName();
        return mcp.substring(mcp.lastIndexOf('.') + 1);
    }

    /** "C03PacketPlayer$C06PacketPlayerPosLook", "S02PacketChat", ... */
    public static String name(Object packet) {
        if (packet == null) return "";
        String mcp = mcpClassName(packet.getClass());
        if (mcp == null) mcp = packet.getClass().getName();
        int dot = mcp.lastIndexOf('.');
        return dot >= 0 ? mcp.substring(dot + 1) : mcp;
    }
}

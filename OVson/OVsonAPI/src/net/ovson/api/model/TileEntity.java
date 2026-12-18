package net.ovson.api.model;

import net.ovson.api.internal.Game;
import net.ovson.api.internal.Mc;

import java.util.Collections;
import java.util.LinkedHashMap;
import java.util.Map;
import java.util.Set;

/**
 * A tile entity (chest, sign, skull, beacon...). {@code type} is the class
 * name (e.g. "TileEntityChest"), {@code name} the block's registry id.
 */
public final class TileEntity {
    public final String type;
    public final String name;

    /** The Minecraft TileEntity (may be null for hand-made instances). */
    private final transient Object handle;

    public TileEntity(String type, String name) {
        this(type, name, null);
    }

    public TileEntity(String type, String name, Object handle) {
        this.type = type;
        this.name = name;
        this.handle = handle;
    }

    public Vec3 getPosition() {
        if (handle == null) return null;
        return Game.fromBlockPos(Mc.call(handle, "net.minecraft.tileentity.TileEntity", "getPos",
                "()Lnet/minecraft/util/BlockPos;"));
    }

    /** Skull owner's name (null if this is not a player skull). */
    public String getSkullData() {
        if (handle == null || !Mc.isInstance("net.minecraft.tileentity.TileEntitySkull", handle)) return null;
        Object profile = Mc.call(handle, "net.minecraft.tileentity.TileEntitySkull", "getPlayerProfile",
                "()Lcom/mojang/authlib/GameProfile;");
        if (profile == null) return null;
        try {
            Object n = profile.getClass().getMethod("getName").invoke(profile);
            return n == null ? null : n.toString();
        } catch (Throwable t) {
            return null;
        }
    }

    /** All NBT tags of this tile entity, values as their NBT string form. */
    @SuppressWarnings("unchecked")
    public Map<String, Object> getNbtData() {
        if (handle == null) return Collections.emptyMap();
        Object tag = Mc.construct("net.minecraft.nbt.NBTTagCompound", "()V");
        if (tag == null) return Collections.emptyMap();
        Mc.call(handle, "net.minecraft.tileentity.TileEntity", "writeToNBT",
                "(Lnet/minecraft/nbt/NBTTagCompound;)V", tag);
        Map<String, Object> out = new LinkedHashMap<>();
        Object keys = Mc.call(tag, "net.minecraft.nbt.NBTTagCompound", "getKeySet", "()Ljava/util/Set;");
        if (keys instanceof Set) {
            for (Object k : (Set<Object>) keys) {
                Object v = Mc.call(tag, "net.minecraft.nbt.NBTTagCompound", "getTag",
                        "(Ljava/lang/String;)Lnet/minecraft/nbt/NBTBase;", k.toString());
                out.put(k.toString(), v == null ? null : v.toString());
            }
        }
        return out;
    }
}

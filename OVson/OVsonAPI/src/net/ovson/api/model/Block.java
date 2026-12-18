package net.ovson.api.model;

import net.ovson.api.internal.Game;
import net.ovson.api.internal.Mc;

/**
 * Snapshot of a block in the world. {@code type} is the registry id without
 * the "minecraft:" prefix ("stone", "air", "flowing_water"...), {@code name}
 * the localized name, {@code variant} the block metadata, and
 * width/height/length the block's bounding box size (1 for a full block).
 */
public final class Block {
    public final String type;
    public final String name;
    public final boolean interactable;
    public final int variant;
    public final int x;
    public final int y;
    public final int z;
    public final float width;
    public final float height;
    public final float length;

    public Block(String type, String name, boolean interactable, int variant, int x, int y, int z, float width, float height, float length) {
        this.type = type;
        this.name = name;
        this.interactable = interactable;
        this.variant = variant;
        this.x = x;
        this.y = y;
        this.z = z;
        this.width = width;
        this.height = height;
        this.length = length;
    }

    public boolean isAir() {
        return "air".equals(type);
    }

    public boolean isLiquid() {
        return type != null && (type.contains("water") || type.contains("lava"));
    }

    public boolean isSolid() {
        return !isAir() && !isLiquid();
    }

    public Vec3 getPosition() {
        return new Vec3(x, y, z);
    }

    private Object mcBlock() {
        Object world = Game.world();
        Object state = Mc.call(world, Game.WORLD, "getBlockState",
                "(Lnet/minecraft/util/BlockPos;)Lnet/minecraft/block/state/IBlockState;", Game.blockPos(x, y, z));
        return Mc.call(state, "net.minecraft.block.state.IBlockState", "getBlock", "()Lnet/minecraft/block/Block;");
    }

    /** Mining hardness (-1 = unbreakable, 0 = instant). */
    public float getHardness() {
        Object b = mcBlock();
        return Mc.getFloat0(Mc.call(b, Game.BLOCK, "getBlockHardness",
                "(Lnet/minecraft/world/World;Lnet/minecraft/util/BlockPos;)F", Game.world(), Game.blockPos(x, y, z)));
    }

    /** Light the block itself emits (0-15). */
    public int getLightLevel() {
        return Mc.getInt0(Mc.call(mcBlock(), Game.BLOCK, "getLightValue", "()I"));
    }

    /** True for blocks you can see through (glass, leaves, slabs, air...). */
    public boolean isTransparent() {
        Object b = mcBlock();
        return b == null || !Mc.getBool0(Mc.call(b, Game.BLOCK, "isOpaqueCube", "()Z"));
    }

    @Override
    public String toString() {
        return "Block{" +
                "type='" + type + '\'' +
                ", name='" + name + '\'' +
                ", x=" + x +
                ", y=" + y +
                ", z=" + z +
                '}';
    }
}

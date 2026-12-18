package net.ovson.api.model;

import net.ovson.api.internal.Game;
import net.ovson.api.internal.Mc;

import java.util.ArrayList;
import java.util.Collections;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;

/**
 * Snapshot of an item stack. {@code type} is the registry id without the
 * "minecraft:" prefix (e.g. "diamond_sword"), {@code name} the unlocalized
 * name, {@code displayName} the shown name (with colour codes).
 */
public final class ItemStack {
    public final String type;
    public final String name;
    public final String displayName;
    public final int stackSize;
    public final int maxStackSize;
    public final int durability;
    public final int maxDurability;
    public final int meta;
    public final boolean isBlock;

    /** The Minecraft ItemStack this snapshot was taken from (may be null). */
    private final transient Object handle;

    public ItemStack(String type, String name, String displayName, int stackSize, int maxStackSize, int durability, int maxDurability, int meta, boolean isBlock) {
        this(type, name, displayName, stackSize, maxStackSize, durability, maxDurability, meta, isBlock, null);
    }

    public ItemStack(String type, String name, String displayName, int stackSize, int maxStackSize, int durability, int maxDurability, int meta, boolean isBlock, Object handle) {
        this.type = type;
        this.name = name;
        this.displayName = displayName;
        this.stackSize = stackSize;
        this.maxStackSize = maxStackSize;
        this.durability = durability;
        this.maxDurability = maxDurability;
        this.meta = meta;
        this.isBlock = isBlock;
        this.handle = handle;
    }

    public boolean isEmpty() {
        return type == null || "air".equals(type) || stackSize <= 0;
    }

    public boolean isDamageable() {
        return maxDurability > 0;
    }

    public float getDurabilityPercent() {
        if (maxDurability > 0) {
            return (float) durability / maxDurability;
        }
        return 1.0f;
    }

    /** Advanced: the Minecraft ItemStack this snapshot came from (null if none). */
    public Object getMinecraftStack() {
        return handle;
    }

    /** True when this is the given item id ("minecraft:stone" or "stone"). */
    public boolean is(String id) {
        return type != null && type.equals(Game.stripNamespace(id));
    }

    /** Tooltip lines as shown in game (with colour codes). */
    @SuppressWarnings("unchecked")
    public List<String> getTooltip() {
        if (handle == null) return Collections.emptyList();
        Object list = Mc.call(handle, Game.ITEM_STACK, "getTooltip",
                "(Lnet/minecraft/entity/player/EntityPlayer;Z)Ljava/util/List;", Game.player(), false);
        if (!(list instanceof List)) return Collections.emptyList();
        List<String> out = new ArrayList<>();
        for (Object o : (List<Object>) list) out.add(String.valueOf(o));
        return out;
    }

    /** Enchantment name (e.g. "enchantment.damage.all") -> level. */
    @SuppressWarnings("unchecked")
    public Map<String, Integer> getEnchantments() {
        Map<String, Integer> out = new LinkedHashMap<>();
        if (handle == null) return out;
        Object map = Mc.callStatic("net.minecraft.enchantment.EnchantmentHelper", "getEnchantments",
                "(Lnet/minecraft/item/ItemStack;)Ljava/util/Map;", handle);
        if (!(map instanceof Map)) return out;
        for (Map.Entry<Object, Object> e : ((Map<Object, Object>) map).entrySet()) {
            int id = Mc.getInt0(e.getKey());
            Object ench = Mc.callStatic("net.minecraft.enchantment.Enchantment", "getEnchantmentById",
                    "(I)Lnet/minecraft/enchantment/Enchantment;", id);
            Object n = Mc.call(ench, "net.minecraft.enchantment.Enchantment", "getName", "()Ljava/lang/String;");
            out.put(n != null ? n.toString() : ("id:" + id), Mc.getInt0(e.getValue()));
        }
        return out;
    }

    public boolean isEnchanted() {
        return handle != null && Mc.getBool0(Mc.call(handle, Game.ITEM_STACK, "isItemEnchanted", "()Z"));
    }

    @Override
    public String toString() {
        return "ItemStack{" +
                "type='" + type + '\'' +
                ", stackSize=" + stackSize +
                '}';
    }
}

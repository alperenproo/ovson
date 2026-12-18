package net.ovson.api.model;

import net.ovson.api.internal.Game;
import net.ovson.api.internal.Mc;

import java.util.ArrayList;
import java.util.Collection;
import java.util.Collections;
import java.util.List;

/**
 * A loaded entity, referenced by its entity id. Every getter reads the live
 * Minecraft entity; when the entity is gone (unloaded/dead) getters return
 * neutral values (0, false, null, "").
 */
public class Entity {
    private final int entityId;

    public Entity(int entityId) {
        this.entityId = entityId;
    }

    public int getEntityId() {
        return this.entityId;
    }

    /** The live Minecraft entity (null when not loaded). */
    protected Object mc() {
        return Game.entityById(entityId);
    }

    /** True while the entity is loaded in the current world. */
    public boolean exists() {
        return mc() != null;
    }

    private Object call(String owner, String name, String desc, Object... args) {
        return Mc.call(mc(), owner, name, desc, args);
    }

    private boolean is(String owner) {
        return Mc.isInstance(owner, mc());
    }

    // ------------------------------------------------------------- identity

    /**
     * Entity kind: the entity's registered name ("Zombie", "Arrow", ...) or
     * "Player" for players.
     */
    public String getType() {
        Object e = mc();
        if (e == null) return "Entity";
        if (Mc.isInstance(Game.PLAYER, e)) return "Player";
        Object s = Mc.callStatic("net.minecraft.entity.EntityList", "getEntityString",
                "(Lnet/minecraft/entity/Entity;)Ljava/lang/String;", e);
        if (s != null) return s.toString();
        return e.getClass().getSimpleName();
    }

    public String getName() {
        Object n = call(Game.ENTITY, "getName", "()Ljava/lang/String;");
        return n == null ? "" : n.toString();
    }

    /** Name with colour codes (team prefix/suffix included for players). */
    public String getDisplayName() {
        Object c = call(Game.ENTITY, "getDisplayName", "()Lnet/minecraft/util/IChatComponent;");
        return c == null ? getName() : Game.chatText(c, true);
    }

    public String getCustomNameTag() {
        Object n = call(Game.ENTITY, "getCustomNameTag", "()Ljava/lang/String;");
        return n == null ? "" : n.toString();
    }

    public String getUUID() {
        Object u = call(Game.ENTITY, "getUniqueID", "()Ljava/util/UUID;");
        return u == null ? "" : u.toString();
    }

    // ---------------------------------------------------------------- state

    public boolean isLiving() { return is(Game.LIVING); }
    public boolean isPlayer() { return is(Game.PLAYER); }

    /** True for your own player. */
    public boolean isUser() {
        Object p = Game.player();
        return p != null && Game.entityId(p) == entityId;
    }

    public boolean isDead() {
        Object e = mc();
        return e == null || Mc.getBool(e, Game.ENTITY, "isDead");
    }

    public boolean onGround() { return Mc.getBool(mc(), Game.ENTITY, "onGround"); }
    public boolean isCollided() { return Mc.getBool(mc(), Game.ENTITY, "isCollided"); }
    public boolean isCollidedHorizontally() { return Mc.getBool(mc(), Game.ENTITY, "isCollidedHorizontally"); }
    public boolean isCollidedVertically() { return Mc.getBool(mc(), Game.ENTITY, "isCollidedVertically"); }
    public boolean inWater() { return Mc.getBool0(call(Game.ENTITY, "isInWater", "()Z")); }
    public boolean inLava() { return Mc.getBool0(call(Game.ENTITY, "isInLava", "()Z")); }
    public boolean isSprinting() { return Mc.getBool0(call(Game.ENTITY, "isSprinting", "()Z")); }
    public boolean isSneaking() { return Mc.getBool0(call(Game.ENTITY, "isSneaking", "()Z")); }
    public boolean isBurning() { return Mc.getBool0(call(Game.ENTITY, "isBurning", "()Z")); }
    public boolean isInvisible() { return Mc.getBool0(call(Game.ENTITY, "isInvisible", "()Z")); }
    public boolean isRiding() { return Mc.getBool0(call(Game.ENTITY, "isRiding", "()Z")); }

    public boolean isUsingItem() {
        return is(Game.PLAYER) && Mc.getBool0(call(Game.PLAYER, "isUsingItem", "()Z"));
    }

    public boolean isSleeping() {
        return is(Game.PLAYER) && Mc.getBool0(call(Game.PLAYER, "isPlayerSleeping", "()Z"));
    }

    public boolean isCreative() {
        if (!is(Game.PLAYER)) return false;
        Object caps = Mc.get(mc(), Game.PLAYER, "capabilities");
        return Mc.getBool(caps, Game.CAPABILITIES, "isCreativeMode");
    }

    public boolean inLiquid() {
        return inWater() || inLava();
    }

    public boolean isOnLadder() {
        return is(Game.LIVING) && Mc.getBool0(call(Game.LIVING, "isOnLadder", "()Z"));
    }

    /** True when standing on the edge of a block (a step outward would fall). */
    public boolean isOnEdge() {
        Object e = mc();
        if (e == null || !onGround()) return false;
        Vec3 p = Game.position(e);
        double r = 0.3;
        double[][] probes = {{r, r}, {-r, r}, {r, -r}, {-r, -r}};
        int below = (int) Math.floor(p.y - 0.01);
        for (double[] o : probes) {
            Object state = Mc.call(Game.world(), Game.WORLD, "getBlockState",
                    "(Lnet/minecraft/util/BlockPos;)Lnet/minecraft/block/state/IBlockState;",
                    Game.blockPos((int) Math.floor(p.x + o[0]), below, (int) Math.floor(p.z + o[1])));
            Object block = Mc.call(state, "net.minecraft.block.state.IBlockState", "getBlock",
                    "()Lnet/minecraft/block/Block;");
            String id = Game.registryName(Mc.getStatic(Game.BLOCK, "blockRegistry"), block);
            if ("air".equals(id)) return true;
        }
        return false;
    }

    // --------------------------------------------------------------- health

    public float getHealth() {
        return is(Game.LIVING) ? Mc.getFloat0(call(Game.LIVING, "getHealth", "()F")) : 0f;
    }

    public float getMaxHealth() {
        return is(Game.LIVING) ? Mc.getFloat0(call(Game.LIVING, "getMaxHealth", "()F")) : 0f;
    }

    public float getAbsorption() {
        return is(Game.LIVING) ? Mc.getFloat0(call(Game.LIVING, "getAbsorptionAmount", "()F")) : 0f;
    }

    public int getHurtTime() { return Mc.getInt(mc(), Game.LIVING, "hurtTime"); }
    public int getMaxHurtTime() { return Mc.getInt(mc(), Game.LIVING, "maxHurtTime"); }

    public int getHunger() {
        if (!is(Game.PLAYER)) return 0;
        Object fs = call(Game.PLAYER, "getFoodStats", "()Lnet/minecraft/util/FoodStats;");
        return Mc.getInt0(Mc.call(fs, "net.minecraft.util.FoodStats", "getFoodLevel", "()I"));
    }

    public float getSaturation() {
        if (!is(Game.PLAYER)) return 0f;
        Object fs = call(Game.PLAYER, "getFoodStats", "()Lnet/minecraft/util/FoodStats;");
        return Mc.getFloat0(Mc.call(fs, "net.minecraft.util.FoodStats", "getSaturationLevel", "()F"));
    }

    public int getAir() { return Mc.getInt0(call(Game.ENTITY, "getAir", "()I")); }

    /** Progress inside the current level (0..1). */
    public float getExperience() { return Mc.getFloat(mc(), Game.PLAYER, "experience"); }
    public int getExperienceLevel() { return Mc.getInt(mc(), Game.PLAYER, "experienceLevel"); }
    public float getFallDistance() { return Mc.getFloat(mc(), Game.ENTITY, "fallDistance"); }
    public int getTicksExisted() { return Mc.getInt(mc(), Game.ENTITY, "ticksExisted"); }

    // ------------------------------------------------------------- position

    public Vec3 getPosition() {
        Object e = mc();
        return e == null ? null : Game.position(e);
    }

    /** Position at the previous tick (for interpolation). */
    public Vec3 getLastPosition() {
        Object e = mc();
        if (e == null) return null;
        return new Vec3(Mc.getDouble(e, Game.ENTITY, "lastTickPosX"),
                Mc.getDouble(e, Game.ENTITY, "lastTickPosY"),
                Mc.getDouble(e, Game.ENTITY, "lastTickPosZ"));
    }

    /** Last position the server sent for this entity. */
    public Vec3 getServerPosition() {
        Object e = mc();
        if (e == null) return null;
        if (isUser()) return getPosition();
        return new Vec3(Mc.getInt(e, Game.ENTITY, "serverPosX") / 32.0,
                Mc.getInt(e, Game.ENTITY, "serverPosY") / 32.0,
                Mc.getInt(e, Game.ENTITY, "serverPosZ") / 32.0);
    }

    /** Block coordinates the entity stands in (floored). */
    public Vec3 getBlockPosition() {
        Vec3 p = getPosition();
        return p == null ? null : p.floor();
    }

    /** Position interpolated for rendering (between last tick and now). */
    public Vec3 getRenderPosition(float partialTicks) {
        Vec3 last = getLastPosition();
        Vec3 now = getPosition();
        return last == null || now == null ? now : last.lerp(now, partialTicks);
    }

    public Vec3 getMotion() {
        Object e = mc();
        if (e == null) return new Vec3(0, 0, 0);
        return new Vec3(Mc.getDouble(e, Game.ENTITY, "motionX"),
                Mc.getDouble(e, Game.ENTITY, "motionY"),
                Mc.getDouble(e, Game.ENTITY, "motionZ"));
    }

    public void setMotion(double x, double y, double z) {
        Object e = mc();
        Mc.set(e, Game.ENTITY, "motionX", x);
        Mc.set(e, Game.ENTITY, "motionY", y);
        Mc.set(e, Game.ENTITY, "motionZ", z);
    }

    /** Client-side position change (other entities snap back on the next server update). */
    public void setPosition(double x, double y, double z) {
        Object e = mc();
        Game.runOnMain(() -> Mc.call(e, Game.ENTITY, "setPosition", "(DDD)V", x, y, z));
    }

    /** Horizontal speed in blocks per tick. */
    public double getSpeed() {
        Vec3 m = getMotion();
        return Math.sqrt(m.x * m.x + m.z * m.z);
    }

    /** Horizontal speed in blocks per second, from the last tick's movement. */
    public double getBPS() {
        Object e = mc();
        if (e == null) return 0;
        double dx = Mc.getDouble(e, Game.ENTITY, "posX") - Mc.getDouble(e, Game.ENTITY, "prevPosX");
        double dz = Mc.getDouble(e, Game.ENTITY, "posZ") - Mc.getDouble(e, Game.ENTITY, "prevPosZ");
        return Math.sqrt(dx * dx + dz * dz) * 20.0;
    }

    public float getYaw() { return Mc.getFloat(mc(), Game.ENTITY, "rotationYaw"); }
    public float getPitch() { return Mc.getFloat(mc(), Game.ENTITY, "rotationPitch"); }
    public void setYaw(float yaw) { Mc.set(mc(), Game.ENTITY, "rotationYaw", yaw); }
    public void setPitch(float pitch) { Mc.set(mc(), Game.ENTITY, "rotationPitch", Math.max(-90f, Math.min(90f, pitch))); }

    /** Same as {@link #setPosition} (kept for compatibility). */
    public void moveTo(double x, double y, double z) {
        setPosition(x, y, z);
    }

    // ---------------------------------------------------------------- items

    public ItemStack getHeldItem() {
        if (!is(Game.LIVING)) return null;
        return Game.toApiStack(call(Game.LIVING, "getHeldItem", "()Lnet/minecraft/item/ItemStack;"));
    }

    /** Armor piece: 0 = boots, 1 = leggings, 2 = chestplate, 3 = helmet. */
    public ItemStack getArmorInSlot(int slot) {
        if (!is(Game.LIVING) || slot < 0 || slot > 3) return null;
        return Game.toApiStack(call(Game.LIVING, "getEquipmentInSlot",
                "(I)Lnet/minecraft/item/ItemStack;", slot + 1));
    }

    /** Sword or axe in hand. */
    public boolean isHoldingWeapon() {
        Object stack = is(Game.LIVING) ? call(Game.LIVING, "getHeldItem", "()Lnet/minecraft/item/ItemStack;") : null;
        Object item = Mc.call(stack, Game.ITEM_STACK, "getItem", "()Lnet/minecraft/item/Item;");
        return Mc.isInstance("net.minecraft.item.ItemSword", item) || Mc.isInstance("net.minecraft.item.ItemAxe", item);
    }

    public boolean isHoldingBlock() {
        Object stack = is(Game.LIVING) ? call(Game.LIVING, "getHeldItem", "()Lnet/minecraft/item/ItemStack;") : null;
        Object item = Mc.call(stack, Game.ITEM_STACK, "getItem", "()Lnet/minecraft/item/Item;");
        return Mc.isInstance("net.minecraft.item.ItemBlock", item);
    }

    @SuppressWarnings("unchecked")
    public List<PotionEffect> getPotionEffects() {
        if (!is(Game.LIVING)) return Collections.emptyList();
        Object col = call(Game.LIVING, "getActivePotionEffects", "()Ljava/util/Collection;");
        if (!(col instanceof Collection)) return Collections.emptyList();
        List<PotionEffect> out = new ArrayList<>();
        String pe = "net.minecraft.potion.PotionEffect";
        for (Object eff : new ArrayList<>((Collection<Object>) col)) {
            out.add(new PotionEffect(
                    Mc.getInt0(Mc.call(eff, pe, "getPotionID", "()I")),
                    String.valueOf(Mc.call(eff, pe, "getEffectName", "()Ljava/lang/String;")),
                    Mc.getInt0(Mc.call(eff, pe, "getAmplifier", "()I")),
                    Mc.getInt0(Mc.call(eff, pe, "getDuration", "()I")),
                    Mc.getBool0(Mc.call(eff, pe, "getIsAmbient", "()Z"))));
        }
        return out;
    }

    public Entity getRidingEntity() {
        return Game.toApi(Mc.get(mc(), Game.ENTITY, "ridingEntity"));
    }

    public Entity getRiddenByEntity() {
        return Game.toApi(Mc.get(mc(), Game.ENTITY, "riddenByEntity"));
    }

    public float getEyeHeight() {
        return Mc.getFloat0(call(Game.ENTITY, "getEyeHeight", "()F"));
    }

    public Vec3 getEyePosition() {
        Object e = mc();
        return e == null ? null : Game.eyes(e);
    }

    public double getDistanceTo(Entity entity) {
        Vec3 a = getPosition();
        Vec3 b = entity == null ? null : entity.getPosition();
        return a == null || b == null ? Double.MAX_VALUE : a.distanceTo(b);
    }

    public double getDistanceTo(Vec3 pos) {
        Vec3 a = getPosition();
        return a == null || pos == null ? Double.MAX_VALUE : a.distanceTo(pos);
    }

    /** Line of sight from this entity's eyes to the other entity (blocks only). */
    public boolean canSee(Entity entity) {
        Object self = mc();
        Object other = entity == null ? null : entity.mc();
        if (self == null || other == null) return false;
        if (Mc.isInstance(Game.LIVING, self)) {
            return Mc.getBool0(Mc.call(self, Game.LIVING, "canEntityBeSeen",
                    "(Lnet/minecraft/entity/Entity;)Z", other));
        }
        Object hit = Mc.call(Game.world(), Game.WORLD, "rayTraceBlocks",
                "(Lnet/minecraft/util/Vec3;Lnet/minecraft/util/Vec3;ZZZ)Lnet/minecraft/util/MovingObjectPosition;",
                Game.mcVec(Game.eyes(self)), Game.mcVec(Game.eyes(other)), false, true, false);
        return hit == null;
    }

    /** {yaw, pitch} to look from this entity's eyes at the other's body centre. */
    public float[] getRotationsTo(Entity entity) {
        Object self = mc();
        Object other = entity == null ? null : entity.mc();
        if (self == null || other == null) return new float[]{getYaw(), getPitch()};
        return Game.rotations(Game.eyes(self), Game.boxCenter(other));
    }

    public float[] getRotationsTo(Vec3 pos) {
        Object self = mc();
        if (self == null || pos == null) return new float[]{getYaw(), getPitch()};
        return Game.rotations(Game.eyes(self), pos);
    }

    @Override
    public boolean equals(Object o) {
        return o instanceof Entity && ((Entity) o).entityId == entityId;
    }

    @Override
    public int hashCode() {
        return entityId;
    }

    @Override
    public String toString() {
        return "Entity{id=" + entityId + ", type=" + getType() + ", name=" + getName() + "}";
    }
}

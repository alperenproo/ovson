package net.ovson.api.player;

import net.ovson.api.internal.Game;
import net.ovson.api.internal.Mc;
import net.ovson.api.model.Entity;
import net.ovson.api.model.Vec3;

import java.util.ArrayList;
import java.util.List;

/**
 * Works out where a player will be, with Minecraft's own movement rules and the
 * blocks of the world: walking, sprinting, sneaking, jumping, steps, ice, slime,
 * soul sand, cobwebs, ladders, water and lava.
 *
 * <pre>
 * SimulatedPlayer p = SimulatedPlayer.of(PlayerAPI.getLocalPlayer());
 * for (int i = 0; i &lt; 20; i++) p.tick();          // one second ahead, keys as they are now
 * Vec3 there = p.getPosition();
 * </pre>
 *
 * Nothing in the game changes. Not simulated: flying, riding, knockback and
 * other entities. Use it on the client thread.
 */
public class SimulatedPlayer {
    public double x, y, z;
    public double motionX, motionY, motionZ;
    public float yaw, pitch;
    public boolean onGround;
    /** Ends by itself when walking into a wall or not forwards, as in the game; it never starts by itself. */
    public boolean isSprinting;
    public boolean isSneaking;

    /** The movement keys: forward 1 (W) or -1 (S), strafe 1 (A) or -1 (D). Since API 1.4. */
    public float forward, strafe;
    /** The jump key. Since API 1.4. */
    public boolean jump;
    /** Walking speed without sprinting: 0.1, more with a speed potion. Since API 1.4. */
    public double speed = 0.10000000149011612;
    /** Level of the jump boost effect, 0 for none. Since API 1.4. */
    public int jumpBoost;
    /** Level of depth strider on the boots. Since API 1.4. */
    public int depthStrider;
    /** Results of the last tick. Since API 1.4. */
    public boolean collidedHorizontally, inWater, inLava, onLadder;
    /** Blocks fallen since the ground; damage starts over 3. Since API 1.4. */
    public float fallDistance;

    /** In the air Minecraft uses the speed worked out at the end of the tick before. */
    private float airSpeed = -1;
    private boolean inWeb;
    private int jumpTicks;
    private double[] box;  // min x, y, z, max x, y, z

    public SimulatedPlayer(double x, double y, double z, float yaw, float pitch) {
        this.x = x;
        this.y = y;
        this.z = z;
        this.yaw = yaw;
        this.pitch = pitch;
    }

    /**
     * Starts from a player as it is now. For yourself the keys are the ones you
     * hold; for others they are guessed from how they move. Null when the player
     * is gone. Since API 1.4.
     */
    public static SimulatedPlayer of(Entity player) {
        Object e = Game.toMc(player);
        if (e == null) return null;
        Vec3 p = Game.position(e);
        SimulatedPlayer s = new SimulatedPlayer(p.x, p.y, p.z, Mc.getFloat(e, Game.ENTITY, "rotationYaw"),
                Mc.getFloat(e, Game.ENTITY, "rotationPitch"));
        s.onGround = player.onGround();
        s.isSprinting = player.isSprinting();
        s.isSneaking = player.isSneaking();
        s.collidedHorizontally = player.isCollidedHorizontally();
        s.inWater = player.inWater();
        s.inWeb = Mc.getBool(e, Game.ENTITY, "isInWeb");
        s.fallDistance = Mc.getFloat(e, Game.ENTITY, "fallDistance");
        Object attribute = Mc.call(e, Game.LIVING, "getEntityAttribute",
                "(Lnet/minecraft/entity/ai/attributes/IAttribute;)Lnet/minecraft/entity/ai/attributes/IAttributeInstance;",
                Mc.getStatic("net.minecraft.entity.SharedMonsterAttributes", "movementSpeed"));
        Object value = Mc.call(attribute, "net.minecraft.entity.ai.attributes.IAttributeInstance", "getAttributeValue", "()D");
        if (value instanceof Double && (Double) value > 0) s.speed = (Double) value / (s.isSprinting ? SPRINT : 1);
        Object boost = Mc.call(e, Game.LIVING, "getActivePotionEffect",
                "(Lnet/minecraft/potion/Potion;)Lnet/minecraft/potion/PotionEffect;",
                Mc.getStatic("net.minecraft.potion.Potion", "jump"));
        if (boost != null) s.jumpBoost = Mc.getInt0(Mc.call(boost, "net.minecraft.potion.PotionEffect", "getAmplifier", "()I")) + 1;
        s.depthStrider = Mc.getInt0(Mc.callStatic("net.minecraft.enchantment.EnchantmentHelper", "getDepthStriderModifier",
                "(Lnet/minecraft/entity/Entity;)I", e));
        if (player.isUser()) {
            s.motionX = Mc.getDouble(e, Game.ENTITY, "motionX");
            s.motionY = Mc.getDouble(e, Game.ENTITY, "motionY");
            s.motionZ = Mc.getDouble(e, Game.ENTITY, "motionZ");
            s.jumpTicks = Mc.getInt(e, Game.LIVING, "jumpTicks");
            Object in = Game.movementInput();
            s.forward = Math.signum(Mc.getFloat(in, Game.MOVEMENT_INPUT, "moveForward"));
            s.strafe = Math.signum(Mc.getFloat(in, Game.MOVEMENT_INPUT, "moveStrafe"));
            s.jump = Mc.getBool(in, Game.MOVEMENT_INPUT, "jump");
        } else {
            // the server only sends positions
            double slowed = s.onGround ? 0.546 : 0.91;
            s.motionX = (p.x - Mc.getDouble(e, Game.ENTITY, "prevPosX")) * slowed;
            s.motionY = s.onGround ? 0 : (p.y - Mc.getDouble(e, Game.ENTITY, "prevPosY") - 0.08) * 0.98;
            s.motionZ = (p.z - Mc.getDouble(e, Game.ENTITY, "prevPosZ")) * slowed;
            if (Math.hypot(s.motionX, s.motionZ) > 0.03) {
                double way = Math.atan2(-s.motionX, s.motionZ) - Math.toRadians(s.yaw);
                s.forward = Math.round(Math.cos(way));
                s.strafe = Math.round(-Math.sin(way));
            }
        }
        return s;
    }

    /** An independent copy, to try two things from the same start. Since API 1.4. */
    public SimulatedPlayer copy() {
        SimulatedPlayer s = new SimulatedPlayer(x, y, z, yaw, pitch);
        s.motionX = motionX; s.motionY = motionY; s.motionZ = motionZ;
        s.onGround = onGround; s.isSprinting = isSprinting; s.isSneaking = isSneaking;
        s.forward = forward; s.strafe = strafe; s.jump = jump; s.speed = speed;
        s.jumpBoost = jumpBoost; s.depthStrider = depthStrider;
        s.collidedHorizontally = collidedHorizontally; s.inWater = inWater; s.inLava = inLava; s.onLadder = onLadder;
        s.fallDistance = fallDistance; s.airSpeed = airSpeed;
        s.inWeb = inWeb; s.jumpTicks = jumpTicks;
        s.box = box == null ? null : box.clone();
        return s;
    }

    /** Where the feet are. Since API 1.4. */
    public Vec3 getPosition() {
        return new Vec3(x, y, z);
    }

    // ------------------------------------------------------------- one tick

    private static final double SPRINT = 1.30000001192092896;
    private static final float[] SIN = new float[65536];

    static {
        for (int i = 0; i < SIN.length; i++) SIN[i] = (float) Math.sin(i * Math.PI * 2 / 65536);
    }

    private static float sin(float a) {
        return SIN[(int) (a * 10430.378f) & 65535];
    }

    private static float cos(float a) {
        return SIN[(int) (a * 10430.378f + 16384) & 65535];
    }

    private static int floor(double v) {
        return (int) Math.floor(v);
    }

    /** Moves one game tick (1/20 second) on. */
    public void tick() {
        World w = new World();
        if (box == null || (box[0] + box[3]) / 2 != x || box[1] != y || (box[2] + box[5]) / 2 != z) {
            box = new double[]{x - 0.3f, y, z - 0.3f, x + 0.3f, y + 1.8f, z + 0.3f};
        }
        touchWater(w);
        inLava = w.lava(new double[]{box[0] + 0.1f, box[1] + 0.4f, box[2] + 0.1f, box[3] - 0.1f, box[4] - 0.4f, box[5] - 0.1f});

        float f = forward, s = strafe;
        if (isSneaking) {
            f = (float) (f * 0.3);
            s = (float) (s * 0.3);
        }
        if (airSpeed < 0) updateAirSpeed();
        if (f < 0.8f || collidedHorizontally) isSprinting = false;

        if (jumpTicks > 0) jumpTicks--;
        if (Math.abs(motionX) < 0.005) motionX = 0;
        if (Math.abs(motionY) < 0.005) motionY = 0;
        if (Math.abs(motionZ) < 0.005) motionZ = 0;
        if (!jump) {
            jumpTicks = 0;
        } else if (inWater || inLava) {
            motionY += 0.04f;
        } else if (onGround && jumpTicks == 0) {
            motionY = 0.42f;
            if (jumpBoost > 0) motionY += jumpBoost * 0.1f;
            if (isSprinting) {
                float a = yaw * 0.017453292f;
                motionX -= sin(a) * 0.2f;
                motionZ += cos(a) * 0.2f;
            }
            jumpTicks = 10;
        }
        travel(w, s * 0.98f, f * 0.98f);
        updateAirSpeed();
    }

    private void updateAirSpeed() {
        airSpeed = isSprinting ? (float) (0.02f + 0.02f * 0.3) : 0.02f;
    }

    private float groundSpeed() {
        return (float) (isSprinting ? speed * SPRINT : speed);
    }

    private void travel(World w, float s, float f) {
        double before = y;
        if (inWater) {
            float slow = 0.8f, push = 0.02f, strider = Math.min(3, depthStrider);
            if (!onGround) strider *= 0.5f;
            if (strider > 0) {
                slow += (0.54600006f - slow) * strider / 3;
                push += (groundSpeed() - push) * strider / 3;
            }
            accelerate(s, f, push);
            move(w);
            motionX *= slow;
            motionY *= 0.8f;
            motionZ *= slow;
            motionY -= 0.02;
            climbOut(w, before);
        } else if (inLava) {
            accelerate(s, f, 0.02f);
            move(w);
            motionX *= 0.5;
            motionY *= 0.5;
            motionZ *= 0.5;
            motionY -= 0.02;
            climbOut(w, before);
        } else {
            float slip = 0.91f;
            if (onGround) slip = w.slipperiness(floor(x), floor(box[1]) - 1, floor(z)) * 0.91f;
            accelerate(s, f, onGround ? groundSpeed() * (0.16277136f / (slip * slip * slip)) : airSpeed);
            onLadder = w.ladder(floor(x), floor(box[1]), floor(z));
            if (onLadder) {
                motionX = Math.max(-0.15f, Math.min(0.15f, motionX));
                motionZ = Math.max(-0.15f, Math.min(0.15f, motionZ));
                fallDistance = 0;
                if (motionY < -0.15) motionY = -0.15;
                if (isSneaking && motionY < 0) motionY = 0;
            }
            move(w);
            onLadder = w.ladder(floor(x), floor(box[1]), floor(z));
            if (collidedHorizontally && onLadder) motionY = 0.2;
            motionY -= 0.08;
            motionY *= 0.98f;
            motionX *= slip;
            motionZ *= slip;
        }
    }

    /** At the edge of water or lava. */
    private void climbOut(World w, double before) {
        if (!collidedHorizontally) return;
        double[] b = offset(box, motionX, motionY + 0.6f - y + before, motionZ);
        if (w.boxes(b).isEmpty() && !w.liquid(b)) motionY = 0.3f;
    }

    private void accelerate(float s, float f, float by) {
        float d = s * s + f * f;
        if (d < 1.0E-4f) return;
        d = (float) Math.sqrt(d);
        if (d < 1) d = 1;
        d = by / d;
        s *= d;
        f *= d;
        float sin = sin(yaw * (float) Math.PI / 180), cos = cos(yaw * (float) Math.PI / 180);
        motionX += s * cos - f * sin;
        motionZ += f * cos + s * sin;
    }

    private void touchWater(World w) {
        double[] b = {box[0] + 0.001, box[1] + 0.4f + 0.001, box[2] + 0.001, box[3] - 0.001, box[4] - 0.4f - 0.001, box[5] - 0.001};
        double[] flow = new double[3];
        inWater = w.water(b, flow);
        if (inWater) {
            fallDistance = 0;
            motionX += flow[0];
            motionY += flow[1];
            motionZ += flow[2];
        }
    }

    private static double[] offset(double[] b, double x, double y, double z) {
        return new double[]{b[0] + x, b[1] + y, b[2] + z, b[3] + x, b[4] + y, b[5] + z};
    }

    /** The box and everything it passes on its way. */
    private static double[] extend(double[] b, double x, double y, double z) {
        return new double[]{b[0] + Math.min(0, x), b[1] + Math.min(0, y), b[2] + Math.min(0, z),
                b[3] + Math.max(0, x), b[4] + Math.max(0, y), b[5] + Math.max(0, z)};
    }

    /** How far {@code b} gets along an axis before it touches one of the boxes. */
    private static double clip(List<double[]> boxes, double[] b, int axis, double d) {
        int p = axis == 0 ? 1 : 0, q = axis == 2 ? 1 : 2;
        for (double[] o : boxes) {
            if (b[p + 3] <= o[p] || b[p] >= o[p + 3] || b[q + 3] <= o[q] || b[q] >= o[q + 3]) continue;
            if (d > 0 && b[axis + 3] <= o[axis]) d = Math.min(d, o[axis] - b[axis + 3]);
            else if (d < 0 && b[axis] >= o[axis + 3]) d = Math.max(d, o[axis + 3] - b[axis]);
        }
        return d;
    }

    private void move(World w) {
        double mx = motionX, my = motionY, mz = motionZ;
        if (inWeb) {
            inWeb = false;
            mx *= 0.25;
            my *= 0.05f;
            mz *= 0.25;
            motionX = motionY = motionZ = 0;
        }
        boolean careful = onGround && isSneaking;
        if (careful) {  // does not leave the edge
            while (mx != 0 && w.boxes(offset(box, mx, -1, 0)).isEmpty()) mx = closer(mx);
            while (mz != 0 && w.boxes(offset(box, 0, -1, mz)).isEmpty()) mz = closer(mz);
            while (mx != 0 && mz != 0 && w.boxes(offset(box, mx, -1, mz)).isEmpty()) {
                mx = closer(mx);
                mz = closer(mz);
            }
        }
        double wantX = mx, wantY = my, wantZ = mz;
        double[] start = box;
        List<double[]> boxes = w.boxes(extend(box, mx, my, mz));
        my = clip(boxes, box, 1, my);
        box = offset(box, 0, my, 0);
        boolean grounded = onGround || wantY != my && wantY < 0;
        mx = clip(boxes, box, 0, mx);
        box = offset(box, mx, 0, 0);
        mz = clip(boxes, box, 2, mz);
        box = offset(box, 0, 0, mz);

        if (grounded && (wantX != mx || wantZ != mz)) {  // up a step, two ways; the farther one counts
            double[] flat = box;
            double flatX = mx, flatY = my, flatZ = mz;
            double step = 0.6f;
            boxes = w.boxes(extend(start, wantX, step, wantZ));

            double up = clip(boxes, extend(start, wantX, 0, wantZ), 1, step);
            double[] one = offset(start, 0, up, 0);
            double oneX = clip(boxes, one, 0, wantX);
            one = offset(one, oneX, 0, 0);
            double oneZ = clip(boxes, one, 2, wantZ);
            one = offset(one, 0, 0, oneZ);

            double up2 = clip(boxes, start, 1, step);
            double[] two = offset(start, 0, up2, 0);
            double twoX = clip(boxes, two, 0, wantX);
            two = offset(two, twoX, 0, 0);
            double twoZ = clip(boxes, two, 2, wantZ);
            two = offset(two, 0, 0, twoZ);

            if (oneX * oneX + oneZ * oneZ > twoX * twoX + twoZ * twoZ) {
                mx = oneX;
                mz = oneZ;
                my = -up;
                box = one;
            } else {
                mx = twoX;
                mz = twoZ;
                my = -up2;
                box = two;
            }
            my = clip(boxes, box, 1, my);
            box = offset(box, 0, my, 0);
            if (flatX * flatX + flatZ * flatZ >= mx * mx + mz * mz) {
                mx = flatX;
                my = flatY;
                mz = flatZ;
                box = flat;
            }
        }
        x = (box[0] + box[3]) / 2;
        y = box[1];
        z = (box[2] + box[5]) / 2;
        collidedHorizontally = wantX != mx || wantZ != mz;
        onGround = wantY != my && wantY < 0;

        if (!inWater) touchWater(w);
        if (onGround) fallDistance = 0;
        else if (my < 0) fallDistance = (float) (fallDistance - my);
        if (wantX != mx) motionX = 0;
        if (wantZ != mz) motionZ = 0;
        Object floor = w.floor(floor(x), floor(y - 0.2f), floor(z));
        boolean slime = floor != null && floor == w.slime;
        if (wantY != my) motionY = slime && !isSneaking && motionY < 0 ? -motionY : slime && !isSneaking ? motionY : 0;
        if (slime && onGround && !careful && !isSneaking && Math.abs(motionY) < 0.1) {
            double d = 0.4 + Math.abs(motionY) * 0.2;
            motionX *= d;
            motionZ *= d;
        }
        for (int bx = floor(box[0] + 0.001); bx <= floor(box[3] - 0.001); bx++)
            for (int by = floor(box[1] + 0.001); by <= floor(box[4] - 0.001); by++)
                for (int bz = floor(box[2] + 0.001); bz <= floor(box[5] - 0.001); bz++) {
                    Object b = w.block(bx, by, bz);
                    if (b == null) continue;
                    if (b == w.soulSand) {
                        motionX *= 0.4;
                        motionZ *= 0.4;
                    } else if (b == w.web) {
                        inWeb = true;
                        fallDistance = 0;
                    }
                }
    }

    private static double closer(double d) {
        return d < 0.05 && d >= -0.05 ? 0 : d > 0 ? d - 0.05 : d + 0.05;
    }

    // ------------------------------------------------------------ the world

    /** What the simulation asks about Minecraft's blocks. Empty air without a world. */
    private static final class World {
        private static final String BLOCKS = "net.minecraft.init.Blocks", STATE = "net.minecraft.block.state.IBlockState",
                LIQUID = "net.minecraft.block.BlockLiquid", BB = "Lnet/minecraft/util/AxisAlignedBB;",
                MATERIAL = "net.minecraft.block.material.Material";

        final Object world = Game.world();
        final Object slime = Mc.getStatic(BLOCKS, "slime_block"), soulSand = Mc.getStatic(BLOCKS, "soul_sand"),
                web = Mc.getStatic(BLOCKS, "web"), ladder = Mc.getStatic(BLOCKS, "ladder"), vine = Mc.getStatic(BLOCKS, "vine");

        private static Object bb(double[] b) {
            return Mc.construct(Game.AABB, "(DDDDDD)V", b[0], b[1], b[2], b[3], b[4], b[5]);
        }

        List<double[]> boxes(double[] area) {
            List<double[]> out = new ArrayList<>();
            if (world == null) return out;
            Object list = Mc.call(world, Game.WORLD, "getCollisionBoxes", "(" + BB + ")Ljava/util/List;", bb(area));
            if (!(list instanceof List)) return out;
            for (Object o : (List<?>) list) {
                out.add(new double[]{Mc.getDouble(o, Game.AABB, "minX"), Mc.getDouble(o, Game.AABB, "minY"),
                        Mc.getDouble(o, Game.AABB, "minZ"), Mc.getDouble(o, Game.AABB, "maxX"),
                        Mc.getDouble(o, Game.AABB, "maxY"), Mc.getDouble(o, Game.AABB, "maxZ")});
            }
            return out;
        }

        private Object state(Object pos) {
            return Mc.call(world, Game.WORLD, "getBlockState",
                    "(Lnet/minecraft/util/BlockPos;)Lnet/minecraft/block/state/IBlockState;", pos);
        }

        Object block(int x, int y, int z) {
            if (world == null) return null;
            return Mc.call(state(Game.blockPos(x, y, z)), STATE, "getBlock", "()Lnet/minecraft/block/Block;");
        }

        private static Object material(Object block) {
            return Mc.call(block, Game.BLOCK, "getMaterial", "()Lnet/minecraft/block/material/Material;");
        }

        float slipperiness(int x, int y, int z) {
            Object b = block(x, y, z);
            return b == null ? 0.6f : Mc.getFloat(b, Game.BLOCK, "slipperiness");
        }

        boolean ladder(int x, int y, int z) {
            Object b = block(x, y, z);
            return b != null && (b == ladder || b == vine);
        }

        /** The block stood on; a fence counts from the block above it. */
        Object floor(int x, int y, int z) {
            Object b = block(x, y, z);
            if (b == null || material(b) != Mc.getStatic(MATERIAL, "air")) return b;
            Object under = block(x, y - 1, z);
            for (String c : new String[]{"BlockFence", "BlockWall", "BlockFenceGate"})
                if (Mc.isInstance("net.minecraft.block." + c, under)) return under;
            return b;
        }

        boolean lava(double[] area) {
            return world != null && Mc.getBool0(Mc.call(world, Game.WORLD, "isMaterialInBB",
                    "(" + BB + "Lnet/minecraft/block/material/Material;)Z", bb(area), Mc.getStatic(MATERIAL, "lava")));
        }

        boolean liquid(double[] area) {
            return world != null && Mc.getBool0(Mc.call(world, Game.WORLD, "isAnyLiquid", "(" + BB + ")Z", bb(area)));
        }

        /** Whether there is water in the area, and the push of its current. */
        boolean water(double[] area, double[] push) {
            if (world == null) return false;
            Object water = Mc.getStatic(MATERIAL, "water");
            boolean found = false;
            Vec3 sum = new Vec3(0, 0, 0);
            int top = SimulatedPlayer.floor(area[4] + 1);
            for (int x = SimulatedPlayer.floor(area[0]); x < SimulatedPlayer.floor(area[3] + 1); x++)
                for (int y = SimulatedPlayer.floor(area[1]); y < top; y++)
                    for (int z = SimulatedPlayer.floor(area[2]); z < SimulatedPlayer.floor(area[5] + 1); z++) {
                        Object pos = Game.blockPos(x, y, z), state = state(pos);
                        Object block = Mc.call(state, STATE, "getBlock", "()Lnet/minecraft/block/Block;");
                        if (block == null || material(block) != water) continue;
                        int level = Mc.getInt0(Mc.call(block, Game.BLOCK, "getMetaFromState",
                                "(Lnet/minecraft/block/state/IBlockState;)I", state));
                        float air = ((level >= 8 ? 0 : level) + 1) / 9f;
                        if (top < (double) (y + 1 - air)) continue;
                        found = true;
                        Vec3 flow = Game.fromMcVec(Mc.call(block, Game.BLOCK, "modifyAcceleration",
                                "(Lnet/minecraft/world/World;Lnet/minecraft/util/BlockPos;Lnet/minecraft/entity/Entity;Lnet/minecraft/util/Vec3;)"
                                        + "Lnet/minecraft/util/Vec3;", world, pos, null, Game.mcVec(sum)));
                        if (flow != null) sum = flow;
                    }
            double length = (float) Math.sqrt(sum.x * sum.x + sum.y * sum.y + sum.z * sum.z);
            if (length >= 1.0E-4) {
                push[0] = sum.x / length * 0.014;
                push[1] = sum.y / length * 0.014;
                push[2] = sum.z / length * 0.014;
            }
            return found;
        }
    }
}

package net.ovson.api.internal;

import net.ovson.api.hooks.Hook;
import net.ovson.api.hooks.HookManager;
import net.ovson.api.model.Entity;
import net.ovson.api.model.Vec3;
import net.ovson.api.render.Render3D;
import net.ovson.api.render.RenderAPI;

/** Lets Minecraft draw an entity once more, as the shape for an outline or fill. Internal: use Render3D. */
public final class EntityShape {
    private EntityShape() {}

    private static final String RENDER = "net.minecraft.client.renderer.entity.Render";
    private static final String MANAGER = "net.minecraft.client.renderer.entity.RenderManager";
    private static final String DO_RENDER = "(Lnet/minecraft/entity/Entity;DDDFF)V";

    private static boolean drawing;
    private static Hook nameHook;

    public static void draw(Entity entity, float pt, float width, boolean soft, int outline, int fill, boolean throughWalls) {
        Object e = entity == null ? null : Game.toMc(entity);
        if (e == null || drawing || (outline == 0 || width <= 0) && fill == 0) return;
        // your own body is not drawn in first person
        if (e == Game.player() && Mc.getInt(Game.settings(), Game.GAME_SETTINGS, "thirdPersonView") == 0) return;
        Vec3[] box = Render3D.entityBox(entity, pt);
        if (box == null) return;
        Object manager = Mc.call(Game.mc(), Game.MINECRAFT, "getRenderManager",
                "()Lnet/minecraft/client/renderer/entity/RenderManager;");
        Object renderer = Mc.call(manager, MANAGER, "getEntityRenderObject",
                "(Lnet/minecraft/entity/Entity;)Lnet/minecraft/client/renderer/entity/Render;", e);
        if (renderer == null) return;
        if (nameHook == null) {
            // the base method only draws the name tag, which is no part of the shape
            nameHook = HookManager.addInternal(RENDER, "doRender", DO_RENDER, call -> {
                if (drawing) call.cancel();
            });
        }
        // arms, swords and bows reach out of the hitbox
        double[] area = {box[0].x - 1, box[0].y - 0.5, box[0].z - 1, box[1].x + 1, box[1].y + 0.7, box[1].z + 1};
        if (!NativeRender.beginEntity(area, !throughWalls, (int) Math.ceil(Math.max(0, width)) + 2)) return;
        drawing = true;
        try {
            GlCache.beforeItem();
            Vec3 at = entity.getRenderPosition(pt).subtract(RenderAPI.getCameraPosition(pt));
            float before = Mc.getFloat(e, Game.ENTITY, "prevRotationYaw"), now = Mc.getFloat(e, Game.ENTITY, "rotationYaw");
            Mc.call(renderer, RENDER, "doRender", DO_RENDER, e, at.x, at.y, at.z, before + (now - before) * pt, pt);
        } finally {
            drawing = false;
            NativeRender.endEntity(outline == 0 ? 0 : width, soft, outline, fill);
        }
    }
}

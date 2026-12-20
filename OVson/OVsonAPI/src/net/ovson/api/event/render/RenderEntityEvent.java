package net.ovson.api.event.render;

import net.ovson.api.event.Cancellable;
import net.ovson.api.event.Event;
import net.ovson.api.model.Entity;

/**
 * Minecraft is about to draw an entity. Cancel it to hide the entity with its
 * name tag and shadow; it stays in the world and can still be hit.
 *
 * Posted for every entity in every frame, so keep the handler short. Do not
 * draw here: use {@link Render3DEvent}. Since API 1.4.
 */
public class RenderEntityEvent extends Event implements Cancellable {
    private final Entity entity;
    private boolean cancelled;

    public RenderEntityEvent(Entity entity) {
        this.entity = entity;
    }

    public Entity getEntity() {
        return entity;
    }

    @Override
    public boolean isCancelled() {
        return cancelled;
    }

    @Override
    public void setCancelled(boolean cancelled) {
        this.cancelled = cancelled;
    }
}

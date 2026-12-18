package net.ovson.api.event.player;

import net.ovson.api.event.Event;
import net.ovson.api.event.Cancellable;

/**
 * Fired around every movement packet the player sends (C03 and its
 * position / look variants).
 *
 * <ul>
 *   <li>{@code isPre() == true}: before the packet is sent. Changing
 *       {@link #yaw}, {@link #pitch} or {@link #onGround} changes what is sent
 *       (applied the same way as {@code PreMotionEvent}, which runs right after
 *       this event and sees these values). Cancelling drops the packet.</li>
 *   <li>{@code isPre() == false}: after it was sent; the fields show what went
 *       out and changing them has no effect.</li>
 * </ul>
 */
public final class UpdateEvent extends Event implements Cancellable {
    private boolean cancelled = false;
    private final boolean pre;

    /** Rotation sent to the server. Writable in the pre phase. */
    public float yaw;
    /** Rotation sent to the server. Writable in the pre phase. */
    public float pitch;
    /** On-ground flag sent to the server. Writable in the pre phase. */
    public boolean onGround;

    public UpdateEvent(boolean pre, float yaw, float pitch, boolean onGround) {
        this.pre = pre;
        this.yaw = yaw;
        this.pitch = pitch;
        this.onGround = onGround;
    }

    /** True before the packet is sent (fields are applied), false after. */
    public boolean isPre() {
        return pre;
    }

    @Override
    public boolean isCancelled() {
        return cancelled;
    }

    /** Only has an effect in the pre phase (the packet is not sent). */
    @Override
    public void setCancelled(boolean cancel) {
        this.cancelled = cancel;
    }
}

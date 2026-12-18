package net.ovson.api.event;

import java.lang.annotation.ElementType;
import java.lang.annotation.Retention;
import java.lang.annotation.RetentionPolicy;
import java.lang.annotation.Target;

/**
 * Marks an event listener method: one parameter, the event type to receive.
 * A handler for a base class (e.g. {@code PacketEvent} or {@code Event})
 * receives all its subclasses too.
 */
@Retention(RetentionPolicy.RUNTIME)
@Target(ElementType.METHOD)
public @interface EventHandler {
    /** Higher runs first. Default 0. */
    int priority() default 0;

    /** Skip this handler when an earlier handler cancelled the event. */
    boolean ignoreCancelled() default false;
}

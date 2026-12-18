package net.ovson.api;

import java.lang.annotation.ElementType;
import java.lang.annotation.Retention;
import java.lang.annotation.RetentionPolicy;
import java.lang.annotation.Target;

@Retention(RetentionPolicy.RUNTIME)
@Target(ElementType.TYPE)
public @interface PluginInfo {
    String name();
    String version() default "1.0";
    String author() default "Unknown";
    String description() default "";
    /**
     * Plugin API version the plugin was written for ("major.minor", see
     * {@link OVsonAPI#VERSION}). OVson refuses to load the plugin when it is
     * newer than the installed API or of another major version. Empty = any.
     */
    String apiVersion() default "";
}

package net.ovson.api.clickgui;

public abstract class CustomSetting {
    private final String name;
    /** The module this setting (or its group) was added to; null before that. */
    private CustomModule module;

    protected CustomSetting(String name) {
        this.name = name;
    }

    public final String getName() {
        return name;
    }

    public abstract String getKind();

    /** Called by CustomModule / CustomGroup when the setting is added. */
    void attach(CustomModule module) {
        this.module = module;
    }

    /** Subclasses call this after their value changed (saves the module's settings). */
    protected final void changed() {
        if (module != null) module.changed();
    }
}

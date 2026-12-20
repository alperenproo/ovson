package net.ovson.api.ui;

import net.ovson.api.internal.HudStore;
import net.ovson.api.internal.Mc;
import net.ovson.api.internal.NativeRender;
import net.ovson.api.internal.Owned;
import net.ovson.api.render.RenderAPI;

/** A display made with {@link Hud#add}. Since API 1.4. */
public final class HudElement {
    static final float MIN_SCALE = 0.5f, MAX_SCALE = 4;
    private static final int MAX_FAILURES = 10;

    final ClassLoader owner;
    final String plugin, name;
    private final Runnable render;
    private float width, height;
    private int failures;

    /** Where it starts when the player has not moved it. */
    private Hud.Anchor defaultAnchor = Hud.Anchor.TOP_LEFT;
    private float defaultX = 5, defaultY = 5;

    /** The part of the screen (0, 0.5 or 1) and the distance of the same part of the element to it. */
    private float anchorX, anchorY, dx = 5, dy = 5, scale = 1;
    private boolean moved, hidden;
    private volatile boolean visible = true;

    HudElement(ClassLoader owner, String plugin, String name, float width, float height, Runnable render) {
        this.owner = owner;
        this.plugin = plugin;
        this.name = name;
        this.render = render;
        setSize(width, height);
    }

    /** Where it is until the player moves it: the distance to a corner or edge, in GUI units. */
    public HudElement position(Hud.Anchor anchor, float x, float y) {
        defaultAnchor = anchor;
        defaultX = x;
        defaultY = y;
        if (!moved) reset();
        return this;
    }

    public void setSize(float width, float height) {
        this.width = Math.max(1, width);
        this.height = Math.max(1, height);
    }

    /** Hides it for now, e.g. outside a game. The player's own choice to hide it stays. */
    public HudElement setVisible(boolean visible) {
        this.visible = visible;
        return this;
    }

    public boolean isVisible() {
        return visible;
    }

    public String getName() {
        return name;
    }

    /** Left edge on the screen, in GUI units. */
    public float getX() {
        return place(anchorX, dx, width * scale, RenderAPI.getDisplayWidth());
    }

    public float getY() {
        return place(anchorY, dy, height * scale, RenderAPI.getDisplayHeight());
    }

    /** The size the player chose, 1 = normal. */
    public float getScale() {
        return scale;
    }

    public void remove() {
        Hud.drop(this);
        Owned.remove(owner, this);
    }

    // --------------------------------------------------------------- internal

    private static float place(float anchor, float d, float size, float screen) {
        return Math.max(0, Math.min(Math.max(0, screen - size), anchor * (screen - size) + d));
    }

    boolean isShown() {
        return visible && !hidden && failures < MAX_FAILURES;
    }

    float shownWidth() {
        return width * scale;
    }

    float shownHeight() {
        return height * scale;
    }

    boolean isHidden() {
        return hidden;
    }

    void setHidden(boolean hidden) {
        this.hidden = hidden;
        HudStore.save(this);
    }

    /** Back to where the plugin put it. */
    void reset() {
        int a = defaultAnchor.ordinal();
        anchorX = a % 3 / 2f;
        anchorY = a / 3 / 2f;
        dx = anchorX == 1 ? -defaultX : defaultX;
        dy = anchorY == 1 ? -defaultY : defaultY;
        scale = 1;
        moved = false;
    }

    /** Puts its left top corner there; it then belongs to the nearest edge or the middle. */
    void moveTo(float x, float y) {
        float w = RenderAPI.getDisplayWidth(), h = RenderAPI.getDisplayHeight(), sw = shownWidth(), sh = shownHeight();
        x = Math.max(0, Math.min(Math.max(0, w - sw), x));
        y = Math.max(0, Math.min(Math.max(0, h - sh), y));
        anchorX = third(x + sw / 2, w);
        anchorY = third(y + sh / 2, h);
        dx = x - anchorX * (w - sw);
        dy = y - anchorY * (h - sh);
        moved = true;
    }

    private static float third(float at, float size) {
        return at < size / 3 ? 0 : at > size * 2 / 3 ? 1 : 0.5f;
    }

    /** The anchored corner stays where it is. */
    void setScale(float scale) {
        this.scale = Math.max(MIN_SCALE, Math.min(MAX_SCALE, Math.round(scale * 10) / 10f));
        moved = true;
    }

    /** What is saved, null when the player changed nothing (internal). */
    public String save() {
        return moved || hidden ? anchorX + " " + anchorY + " " + dx + " " + dy + " " + scale + " " + hidden + " " + moved : null;
    }

    public void load(String saved) {
        String[] p = saved.split(" ");
        hidden = Boolean.parseBoolean(p[5]);
        if (!Boolean.parseBoolean(p[6])) return;
        anchorX = Float.parseFloat(p[0]);
        anchorY = Float.parseFloat(p[1]);
        dx = Float.parseFloat(p[2]);
        dy = Float.parseFloat(p[3]);
        setScale(Float.parseFloat(p[4]));
    }

    /** Name it is saved under (internal). */
    public String key() {
        return plugin + "/" + name;
    }

    void draw() {
        if (!NativeRender.pushElement(getX(), getY(), scale)) return;
        try {
            render.run();
            failures = 0;
        } catch (Throwable t) {
            StackTraceElement[] at = t.getStackTrace();
            Mc.debug("HUD element " + key() + " threw " + t + (at.length > 0 ? " at " + at[0] : ""));
            if (++failures == MAX_FAILURES) Mc.debug("HUD element " + key() + " failed " + MAX_FAILURES + " times and is hidden");
        } finally {
            NativeRender.popElement();
        }
    }
}

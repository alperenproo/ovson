package net.ovson.api.clickgui;

/** A color setting with a color picker in the ClickGUI. */
public class CustomColor extends CustomSetting {
    private int r, g, b, a;
    private final SettingCallback<Integer> callback;

    /** White, no callback. */
    public CustomColor(String name) {
        this(name, 0xFFFFFFFF, null);
    }

    /** Starts at argb (0xAARRGGBB); the callback receives the new ARGB value. */
    public CustomColor(String name, int argb, SettingCallback<Integer> callback) {
        super(name);
        this.callback = callback;
        r = (argb >> 16) & 0xFF;
        g = (argb >> 8) & 0xFF;
        b = argb & 0xFF;
        a = (argb >>> 24) & 0xFF;
    }

    public String getKind() {
        return "color";
    }

    /** {r, g, b, a}, each 0-255. */
    public int[] getValue() {
        return new int[]{r, g, b, a};
    }

    public void setValue(int r, int g, int b, int a) {
        int before = getARGB();
        this.r = clamp(r);
        this.g = clamp(g);
        this.b = clamp(b);
        this.a = clamp(a);
        if (getARGB() != before) {
            if (callback != null) callback.onChange(getARGB());
            changed();
        }
    }

    /** 0xAARRGGBB. */
    public int getARGB() {
        return (a << 24) | (r << 16) | (g << 8) | b;
    }

    public void setARGB(int argb) {
        setValue((argb >> 16) & 0xFF, (argb >> 8) & 0xFF, argb & 0xFF, (argb >>> 24) & 0xFF);
    }

    private static int clamp(int v) {
        return Math.max(0, Math.min(255, v));
    }
}

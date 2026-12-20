package net.ovson.api.clickgui;

public class CustomKeybind extends CustomSetting {
    private int keyCode;
    private final SettingCallback<Integer> callback;

    public CustomKeybind(String name) {
        this(name, 0, null);
    }

    /** {@code callback} gets the new LWJGL key code (0 = unbound) when the key changes. Since API 1.3. */
    public CustomKeybind(String name, SettingCallback<Integer> callback) {
        this(name, 0, callback);
    }

    /** {@code defaultKey} is an LWJGL key code (0 = unbound). Since API 1.3. */
    public CustomKeybind(String name, int defaultKey, SettingCallback<Integer> callback) {
        super(name);
        this.keyCode = defaultKey;
        this.callback = callback;
    }

    public String getKind() {
        return "keybind";
    }

    /** True while the bound key is held (LWJGL key code, 0 = unbound). */
    public boolean isPressed() {
        return keyCode > 0 && net.ovson.api.input.KeybindAPI.isKeyDown(keyCode);
    }

    public int getValue() {
        return keyCode;
    }

    public void setValue(int keyCode) {
        if (this.keyCode != keyCode) {
            this.keyCode = keyCode;
            if (callback != null) callback.onChange(keyCode);
            changed();
        }
    }
}

package net.ovson.api.clickgui;

public class CustomKeybind extends CustomSetting {
    private int keyCode;
    
    public CustomKeybind(String name) {
        super(name);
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
            changed();
        }
    }
}

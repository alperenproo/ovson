package net.ovson.api.ui;

import net.ovson.api.render.RenderAPI;

import java.util.function.Consumer;

/** A number between two limits, chosen by dragging or with the mouse wheel. Since API 1.4. */
public class Slider extends Widget {
    private final String text;
    private final float min, max, step;
    private final Consumer<Float> onChange;
    private float value;

    /**
     * @param step     the value is a multiple of this from {@code min}; 0 for any value
     * @param onChange gets every new value the player chooses; may be null
     */
    public Slider(float x, float y, float width, float height, String text, float min, float max, float step, float value,
                  Consumer<Float> onChange) {
        super(x, y, width, height);
        this.text = text == null ? "" : text;
        this.min = min;
        this.max = Math.max(min, max);
        this.step = Math.max(0, step);
        this.value = limit(value);
        this.onChange = onChange;
    }

    private float limit(float v) {
        if (step > 0) v = min + Math.round((v - min) / step) * step;
        return Math.max(min, Math.min(max, v));
    }

    public final float getValue() {
        return value;
    }

    public final void setValue(float value) {
        this.value = limit(value);
    }

    private void choose(float v) {
        v = limit(v);
        if (v == value) return;
        value = v;
        if (onChange != null) onChange.accept(v);
    }

    @Override
    protected void render(int mouseX, int mouseY, float partialTicks) {
        box(isHovered(mouseX, mouseY), false);
        float part = max > min ? (value - min) / (max - min) : 0;
        if (part * width > 1) RenderAPI.drawRoundedRect(x, y, part * width, height, 3, isEnabled() ? 0xA05599FF : 0x60808088);
        RenderAPI.drawRect(x + Math.max(0, part * width - 1), y, 1, height, isEnabled() ? TEXT : DIM);
        String shown = step >= 1 && step == Math.rint(step) && min == Math.rint(min) ? Integer.toString(Math.round(value))
                : String.format(java.util.Locale.ROOT, "%.2f", value);
        RenderAPI.drawCenteredString(fit(text.isEmpty() ? shown : text + ": " + shown, width - 6), x + width / 2, textY(),
                isEnabled() ? TEXT : DIM);
    }

    @Override
    protected void mouseClicked(int mouseX, int mouseY, int button) {
        if (button == 0) choose(min + (mouseX - x) / width * (max - min));
    }

    @Override
    protected void mouseDragged(int mouseX, int mouseY, int button) {
        mouseClicked(mouseX, mouseY, button);
    }

    @Override
    protected boolean mouseScrolled(int mouseX, int mouseY, int amount) {
        choose(value + amount * (step > 0 ? step : (max - min) / 50));
        return true;
    }
}

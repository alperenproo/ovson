package net.ovson.api.ui;

import net.ovson.api.render.RenderAPI;

/** Runs something when it is clicked. Since API 1.4. */
public class Button extends Widget {
    private String text;
    private final Runnable action;

    public Button(float x, float y, float width, float height, String text, Runnable action) {
        super(x, y, width, height);
        this.text = text;
        this.action = action;
    }

    public final String getText() {
        return text;
    }

    public final void setText(String text) {
        this.text = text;
    }

    @Override
    protected void render(int mouseX, int mouseY, float partialTicks) {
        boolean over = isHovered(mouseX, mouseY);
        box(over, over && isEnabled());
        RenderAPI.drawCenteredString(fit(text, width - 6), x + width / 2, textY(), isEnabled() ? TEXT : DIM);
    }

    @Override
    protected void mouseClicked(int mouseX, int mouseY, int button) {
        if (button == 0 && action != null) action.run();
    }
}

package net.ovson.api.clickgui;
import java.util.List;
import java.util.ArrayList;

public class CustomGroup extends CustomSetting {
    private List<CustomSetting> children = new ArrayList<>();
    
    public CustomGroup(String name) {
        super(name);
    }
    
    private CustomModule module;

    public void addSetting(CustomSetting setting) {
        children.add(setting);
        if (module != null) setting.attach(module);
    }

    @Override
    void attach(CustomModule module) {
        super.attach(module);
        this.module = module;
        for (CustomSetting child : children) child.attach(module);
    }
    
    public List<CustomSetting> getChildren() {
        return children;
    }
    
    public String getKind() {
        return "group";
    }
}

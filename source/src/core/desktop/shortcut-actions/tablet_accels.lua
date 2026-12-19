local gi = require("LuaGObject")
local Gtk = gi.require("Gtk","3.0")
local Gdk=gi.Gdk
local keys = {}
local MOD = Gdk.ModifierType
local ctrl, alt, shift = MOD.CONTROL_MASK, MOD.MOD1_MASK, MOD.SHIFT_MASK
local textShortcuts={a=true,c=true,x=true,v=true,z=true,y=true}

function keys.label(key)
    if key=="" then return "未绑定" end
    return Gtk.accelerator_get_label(Gtk.accelerator_parse(key))
end

function keys.capture(code,state)
    local name=Gdk.keyval_name(code) or ""
    if name:match("^[A-Za-z]+_[LR]$") then return end
    local mask=MOD(state)
    local mod=mask & (ctrl | alt | shift)
    if name=="Escape" or name=="Return" or name=="Tab" or name=="ISO_Left_Tab"
        or (mask & (MOD.SUPER_MASK | MOD.META_MASK | MOD.MOD4_MASK))~=0
        or (mod & alt~=0 and (name=="F4" or name=="space"))
        or ((mod & (ctrl|alt))==(ctrl|alt) and name=="Delete") then
        return nil,"这个组合由系统或窗口使用，请换一个。"
    end
    if (mod & (ctrl|alt))==0 and not name:match("^F%d+$") then
        return nil,"请使用带 Ctrl、Alt 的组合键，或使用功能键。"
    end
    code=Gdk.keyval_to_lower(code)
    if mod==ctrl and textShortcuts[Gdk.keyval_name(code)] then return nil,"这个组合用于文本编辑，请换一个。" end
    if not Gtk.accelerator_valid(code,mod) then return nil,"这个键不能作为快捷键。" end
    return Gtk.accelerator_name(code,mod)
end

function keys.conflict(host,key,own)
    if key=="" then return end
    local code,mods=Gtk.accelerator_parse(key)
    if code==0 or not keys.capture(code,mods) then return "这个键用于文字、系统或窗口操作，请换一个。" end
    for _,owner in ipairs(host:get_actions_for_accel(key)) do
        if owner~=own then return "Xournal++ 已使用这个组合键，请换一个。" end
    end
end
return keys

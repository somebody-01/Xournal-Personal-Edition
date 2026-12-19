local gi=require("LuaGObject")
local Gtk=gi.require("Gtk","3.0")
local Gdk=gi.Gdk
local library=require("tablet_library")
local keys=require("tablet_accels")
local ui={}
local function label(value)
    return Gtk.Label {label=value or "", xalign=0, wrap=true, selectable=false}
end
local function row() return Gtk.Box {orientation=Gtk.Orientation.HORIZONTAL,spacing=8} end
local function add(box,w,expand) box:pack_start(w,expand or false,expand or false,0) end
local function makeDialog(parent,title)
    local dialog=Gtk.Dialog {title=title, transient_for=parent, modal=true, destroy_with_parent=true,
                            resizable=true, default_width=470}
    local content=dialog:get_content_area()
    content:set_border_width(16)
    content:set_spacing(8)
    return dialog,content
end
local function message(errorText) return (tostring(errorText):gsub("^.-%.lua:%d+:%s*","")) end
function ui.notice(parent,body)
    local d=Gtk.MessageDialog {transient_for=parent,modal=true,text=message(body),buttons=Gtk.ButtonsType.OK}
    d:run()
    d:destroy()
end

function ui.edit(api,saved,fromWidth,parent)
    local current,captureError=library.capture()
    if fromWidth and not current then ui.notice(api.window,captureError); return end
    local d,box=makeDialog(parent or api.window,saved and "编辑快捷动作" or "新建快捷动作")
    d:add_button("取消",Gtk.ResponseType.CANCEL)
    d:add_button("保存",Gtk.ResponseType.OK)
    d:set_default_response(Gtk.ResponseType.OK)

    local name=Gtk.Entry {placeholder_text="例如：演算用的蓝笔",max_length=80,activates_default=true}
    local kind=Gtk.ComboBoxText {}
    kind:append("brush","画布工具")
    kind:append("command","Xournal++ 操作")
    local info=label("")
    local capture=Gtk.Button {label="改用画布当前设置"}
    capture:set_sensitive(current~=nil)
    capture:set_tooltip_text(current and library.describe(current) or captureError)
    local brush=row()
    add(brush,info,true)
    add(brush,capture)
    local ops=Gtk.ComboBoxText {}
    for _,cmd in ipairs(library.commands) do ops:append(cmd.id,cmd.name) end
    local keyEntry=Gtk.Entry {editable=false,can_focus=true,placeholder_text="点这里，然后按想用的组合键"}
    local clear=Gtk.Button {label="清除"}
    local keyRow=row()
    add(keyRow,keyEntry,true)
    add(keyRow,clear)
    local status=label("")
    add(box,label("动作名称")); add(box,name)
    add(box,label("动作内容")); add(box,kind); add(box,brush); add(box,ops)
    add(box,label("快捷键（可选）")); add(box,keyRow)
    add(box,label("用 Wacom 板键触发时，在 Wacom Center 指定相同的组合键。")); add(box,status)

    local snapshot=saved and saved.tool~="command" and library.copy(saved) or current
    local key=saved and saved.key or ""
    local lastSuggested
    local function proposeName(text)
        if name:get_text()=="" or name:get_text()==lastSuggested then name:set_text(text) end
        lastSuggested=text
    end
    local function refresh()
        local isBrush=kind:get_active_id()=="brush"
        brush:set_visible(isBrush)
        ops:set_visible(not isBrush)
        if isBrush then
            info:set_text(snapshot and library.describe(snapshot) or captureError)
            if snapshot then proposeName(library.describe(snapshot):gsub("　"," ")) end
        else proposeName(ops:get_active_text() or "") end
    end
    local function showKey()
        keyEntry:set_text(key=="" and "" or keys.label(key))
        clear:set_sensitive(key~="")
    end
    capture.on_clicked=function()
        snapshot=current
        refresh()
        status:set_text("已读取画布设置，点击“保存”应用。")
    end
    clear.on_clicked=function() key=""; showKey(); status:set_text("") end
    keyEntry.on_key_press_event=function(_,event)
        local ev=event.key
        local k=Gdk.keyval_name(ev.keyval)
        if k=="Tab" or k=="ISO_Left_Tab" or k=="Escape" or k=="Return" then return false end
        local value,why=keys.capture(ev.keyval,ev.state)
        if value then
            key=value
            showKey()
            status:set_text("")
        elseif why then status:set_text(why) end
        return true
    end
    if saved then name:set_text(saved.name) end
    ops:set_active_id(saved and saved.command or library.commands[1].id)
    kind:set_active_id((saved and saved.tool=="command" or not snapshot) and "command" or "brush")
    kind.on_changed=refresh
    ops.on_changed=refresh
    d:show_all()
    refresh()
    showKey()
    name:grab_focus()
    name:select_region(0,-1)
    local result
    while d:run()==Gtk.ResponseType.OK do
        local val=kind:get_active_id()=="command" and {tool="command",command=ops:get_active_id()} or snapshot
        if val then
            val=library.copy(val)
            val.name=library.trimName(name:get_text())
            val.key=key
            local ok,value=pcall(api.change,saved and saved.id,val)
            if ok then result=value; break end
            status:set_text(message(value))
        else status:set_text(captureError or "请先选择可保存的工具。") end
    end
    d:destroy()
    return result
end

function ui.manage(api)
    local d,box=makeDialog(api.window,"快捷动作")
    d:add_button("关闭",Gtk.ResponseType.CLOSE)
    local combo=Gtk.ComboBoxText {}
    local info=label("")
    local hotkey=label("")
    local status=label("")
    local controls=row()
    local new=Gtk.Button {label="新建动作…"}
    local edit=Gtk.Button {label="编辑…"}
    local remove=Gtk.Button {label="删除…"}
    local pin=Gtk.Button {label="放到右侧工具栏"}
    add(box,combo); add(box,info); add(box,hotkey)
    add(controls,new); add(controls,edit); add(controls,remove)
    controls:pack_end(pin,false,false,0)
    add(box,controls); add(box,status)
    local function chosen() return library.find(api.store,tonumber(combo:get_active_id())) end
    local function details()
        local v=chosen()
        edit:set_sensitive(v~=nil)
        remove:set_sensitive(v~=nil)
        pin:set_sensitive(v~=nil and api.pin~=nil)
        if v then
            info:set_text(library.describe(v))
            hotkey:set_text("快捷键　"..keys.label(v.key))
            status:set_text(api.keyConflicts[v.id] or "")
        else
            info:set_text("先在画布上选好工具、颜色和宽度，再点“新建动作”。")
            hotkey:set_text("")
            status:set_text("")
        end
    end
    local function list(selected)
        combo:remove_all()
        for _,v in ipairs(api.store.list) do combo:append(tostring(v.id),v.name) end
        combo:set_visible(#api.store.list>0)
        if selected then combo:set_active_id(tostring(selected)) else combo:set_active(0) end
        details()
    end
    combo.on_changed=details
    local function editAction(v)
        local saved=ui.edit(api,v,false,d)
        if saved then list(saved.id); status:set_text("已保存。") end
    end
    new.on_clicked=function() editAction(nil) end
    edit.on_clicked=function() editAction(chosen()) end
    pin.on_clicked=function()
        local v=chosen()
        if not v then return end
        local ok,err=pcall(api.pin,v.id)
        status:set_text(ok and "动作已放在工具栏中。" or message(err))
    end
    remove.on_clicked=function()
        local v=chosen()
        if not v then return end
        local confirm=Gtk.MessageDialog {transient_for=d,modal=true, text="删除“"..v.name.."”？",
            secondary_text="同时移除这个动作的快捷键和工具栏按钮。"}
        confirm:add_button("取消",Gtk.ResponseType.CANCEL)
        confirm:add_button("删除",Gtk.ResponseType.OK)
        confirm:set_default_response(Gtk.ResponseType.CANCEL)
        local yes=confirm:run()==Gtk.ResponseType.OK
        confirm:destroy()
        if yes then
            local ok,err=pcall(api.change,v.id,nil)
            if ok then list(nil); status:set_text("动作已删除。") else status:set_text(message(err)) end
        end
    end
    d:show_all()
    list(nil)
    if #api.store.list==0 then new:grab_focus() end
    d:run()
    d:destroy()
end
return ui

local gi = require("LuaGObject")
local Gtk = gi.require("Gtk","3.0")
local Gio = gi.Gio
local library = require("tablet_library")
local keys = require("tablet_accels")
local ui = require("tablet_settings")
local store, host, window, stateProblem
local installed, keyConflicts = {}, {}
local function actionName(id) return "tablet-tool-action-"..id end
local function buttonId(id) return "TABLET_ACTION_"..id end
local icons = {pen="xopp-tool-pencil", highlighter="xopp-tool-highlighter", eraser="xopp-tool-eraser", command="system-run-symbolic"}

local function addWindowAction(name, run)
    if window:lookup_action(name) then return end
    local action = Gio.SimpleAction.new(name,nil)
    action.on_activate = function()
        local ok, reason = pcall(run)
        if not ok then ui.notice(window, tostring(reason)) end
    end
    window:add_action(action)
end

local function sync()
    local current = {}
    for _,v in ipairs(store.list) do current[v.id] = true end
    -- Release deleted and changed bindings first, including keys moved across actions by another process.
    for id, previous in pairs(installed) do
        local value = library.find(store,id)
        if not value or value.key ~= previous.key then host:set_accels_for_action("win."..actionName(id), {}) end
        if not current[id] then
            window:remove_action(actionName(id))
            app.removeActionToolbarButton(buttonId(id))
            installed[id], keyConflicts[id] = nil, nil
        end
    end
    for _,v in ipairs(store.list) do
        local id, name = v.id, actionName(v.id)
        if not installed[id] then
            addWindowAction(name, function()
                local chosen = library.find(store,id)
                if chosen then library.apply(chosen) end
            end)
        end
        if not installed[id] or installed[id].name ~= v.name or installed[id].tool ~= v.tool then
            app.setActionToolbarButton(buttonId(id), v.name, icons[v.tool], name)
        end
        local problem = keys.conflict(host, v.key, "win."..name)
        host:set_accels_for_action("win."..name, not problem and v.key~="" and {v.key} or {})
        keyConflicts[id], installed[id] = problem, library.copy(v)
    end
end

local function reload()
    local ok, value = pcall(library.load, app.getFolder("config"))
    if not ok then stateProblem = tostring(value); return end
    store, stateProblem = value, nil
    sync()
end

local function open(newTool)
    reload()
    if stateProblem then ui.notice(window,stateProblem); return end
    local api = {
        store=store, window=window, keyConflicts=keyConflicts,
        change=function(id,v)
            if v then
                local issue = keys.conflict(host,v.key,id and ("win."..actionName(id)))
                assert(not issue,issue)
            end
            local saved=library.change(store,id,v)
            sync()
            return saved
        end,
        pin=function(id)
            assert(app.pinActionToolbarButton(buttonId(id)), "未能将动作加入当前工具栏。")
        end,
    }
    if newTool then ui.edit(api,nil,true) else ui.manage(api) end
end

function openTabletActionManager() open(false) end
function saveTabletToolAction() open(true) end

function initUi(windowId)
    host = assert(Gio.Application.get_default())
    window = assert(host:get_window_by_id(windowId), "找不到快捷动作所属的主窗口。")
    assert(Gtk.ApplicationWindow:is_type_of(window))
    addWindowAction("open-tablet-action-manager",openTabletActionManager)
    addWindowAction("save-tablet-tool-action",saveTabletToolAction)
    reload()
end

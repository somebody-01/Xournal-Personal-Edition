local gi = require("LuaGObject")
local Gio = gi.Gio
local library = {}
library.tools = {pen="钢笔", highlighter="荧光笔", eraser="橡皮擦"}
library.modes = {default="局部擦除", whiteout="白色覆盖", deleteStroke="整笔擦除"}
local drawing = {
    default={label="徒手"},
    line={label="直线",action="line"}, rectangle={label="矩形",action="rectangle"},
    ellipse={label="椭圆",action="ellipse"}, arrow={label="箭头",action="arrow"},
    doubleArrow={label="双箭头",action="double-arrow"},
    drawCoordinateSystem={label="坐标轴",action="coordinate-system"},
    strokeRecognizer={label="形状识别",action="shape-recognizer"},
    spline={label="样条 / 多边形",action="spline"},
}
local lineStyles={plain="实线",dash="虚线",dashdot="点划线",dot="点线"}
library.commands = require("tablet_actions")
local commandsById = {}
for _, cmd in ipairs(library.commands) do commandsById[cmd.id] = cmd end

-- Lua's %s/%c examine UTF-8 one byte at a time and depend on the host's C locale.
local controls = "[%z\1-\31\127]"
function library.trimName(name)
    local units, first, last = {}, nil, nil
    for _,code in utf8.codes(name) do
        units[#units+1]=utf8.char(code)
        if not gi.GLib.unichar_isspace(code) then
            first, last=first or #units,#units
        end
    end
    return first and table.concat(units,"",first,last) or ""
end

function library.copy(value)
    local result = {}
    for k,v in pairs(value) do result[k] = v end
    return result
end

function library.capture()
    local info = app.getToolInfo("active")
    local tool = info.type
    if not library.tools[tool] then return nil, "请先在画布上选好钢笔、荧光笔或橡皮擦。" end
    local width = app.getExactToolWidth("active")
    if not (width >= 0.05 and width <= 20) then return nil, "请选择 0.05 至 20 毫米内的宽度。" end
    local value = {tool=tool, width=width, key=""}
    if tool == "eraser" then
        value.mode = app.getToolInfo("eraser").type
        if not library.modes[value.mode] then return nil, "无法读取当前橡皮擦模式。" end
    else
        value.color = info.color
        value.drawing = drawing[info.drawingType] and info.drawingType or "default"
        if tool=="pen" then value.style=info.lineStyle or "plain" end
    end
    return value
end

function library.describe(v)
    if v.tool == "command" then return commandsById[v.command].name end
    local width = ("%.4f"):format(v.width):gsub("0+$", ""):gsub("%.$","")
    local detail = v.tool == "eraser" and library.modes[v.mode] or ("#%06X"):format(v.color)
    if v.drawing and v.drawing~="default" then detail=detail.."　"..drawing[v.drawing].label end
    if v.style and v.style~="plain" then detail=detail.."　"..(lineStyles[v.style] or "自定义虚线") end
    return ("%s　%s 毫米　%s"):format(library.tools[v.tool], width, detail)
end

function library.apply(v)
    if v.tool == "command" then commandsById[v.command].run(); return end
    app.changeActionState("select-tool", app.C["Tool_"..v.tool])
    app.setExactToolWidth(v.tool, v.width)
    if v.tool == "eraser" then
        app.changeActionState("tool-eraser-type", app.C["EraserType_"..v.mode])
    else
        local desired=drawing[v.drawing or "default"].action
        if desired then
            local action="tool-draw-"..desired
            if not app.getActionState(action) then app.changeActionState(action,true) end
        else
            for _,spec in pairs(drawing) do
                local action=spec.action and ("tool-draw-"..spec.action)
                if action and app.getActionState(action) then app.changeActionState(action,false); break end
            end
        end
        if v.tool=="pen" and v.style then app.changeActionState("tool-pen-line-style",v.style) end
        app.changeToolColor({color=v.color, selection=false})
    end
end

local function validate(v)
    assert(type(v.name) == "string" and not v.name:find(controls) and library.trimName(v.name)~="",
           "请输入动作名称，名称中不能使用制表符或换行。")
    assert(utf8.len(v.name) and utf8.len(v.name) <= 80, "动作名称最多可用 80 个字。")
    assert(type(v.key) == "string" and not v.key:find(controls), "快捷键格式无效。")
    if v.tool == "command" then
        assert(commandsById[v.command], "无法识别此原生操作。")
    else
        assert(library.tools[v.tool] and type(v.width) == "number" and v.width >= 0.05 and v.width <= 20, "画笔参数无效。")
        if v.tool == "eraser" then assert(library.modes[v.mode], "橡皮擦模式无效。")
        else
            assert(math.type(v.color) == "integer" and v.color >= 0 and v.color <= 0xffffff, "颜色无效。")
            assert(not v.drawing or drawing[v.drawing],"绘图方式无效。")
            assert(not v.style or lineStyles[v.style] or v.style:match("^cust: [%d%. ]+$"),"钢笔线型无效。")
        end
    end
end

local function serialize(nextId, list)
    local lines = {"v3\t"..nextId.."\n"}
    for _,v in ipairs(list) do
        local detail = v.command or v.mode or ("%06X"):format(v.color)
        local width = v.width and ("%.17g"):format(v.width) or ""
        lines[#lines+1] = table.concat({v.id,v.name,v.key,v.tool,width,detail,v.drawing or "",v.style or ""}, "\t").."\n"
    end
    return table.concat(lines)
end

function library.load(folder)
    local store = {nextId=1, list={}, file=Gio.File.new_for_path(folder.."/named-actions-v2.tsv")}
    if not store.file:query_exists(nil) then return store end
    local data, etag = store.file:load_contents(nil)
    assert(data, tostring(etag))
    store.etag = etag
    local version, head, body = data:match("^v([23])\t(%d+)\r?\n(.*)$")
    assert(version, "动作文件格式无效。")
    store.nextId = assert(math.tointeger(tonumber(head)))
    assert(store.nextId > 0, "动作编号无效。")
    local ids, names, keys = {}, {}, {}
    for rawLine in body:gmatch("[^\n]+") do
        local line=rawLine:gsub("\r$","")
        local fields="^(%d+)\t([^\t]+)\t([^\t]*)\t([%a]+)\t([^\t]*)\t([^\t]+)"
        if version=="3" then fields=fields.."\t([^\t]*)\t([^\t]*)" end
        local id,name,key,tool,width,detail,shape,style=line:match(fields.."$")
        id = tonumber(id)
        assert(id and id>0 and id<store.nextId and not ids[id], "动作编号损坏或重复。")
        local v = {id=id, name=name, key=key, tool=tool, width=tonumber(width)}
        v.drawing=shape~="" and shape or nil
        v.style=style~="" and style or nil
        if tool=="command" then v.command=detail elseif tool=="eraser" then v.mode=detail
        else v.color=tonumber(detail,16) end
        validate(v)
        assert(not names[name] and (key=="" or not keys[key]), "动作名称或按键重复。")
        ids[id], names[name], keys[key] = true, true, true
        store.list[#store.list+1] = v
    end
    return store
end

function library.find(store,id)
    for i,v in ipairs(store.list) do if v.id==id then return v,i end end
end

-- Save the entire small library in one atomic replacement and detect concurrent edits by another window.
function library.change(store, id, value)
    local list, nextId, replaced = {}, store.nextId, false
    if value then
        validate(value)
        for _,other in ipairs(store.list) do
            if other.id ~= id then
                assert(other.name ~= value.name, "这个名称已经用过，请换一个。")
                assert(value.key == "" or value.key ~= other.key, "快捷键已用于“"..other.name.."”。")
            end
        end
        value = library.copy(value)
        value.id = id or nextId
    end
    for _,v in ipairs(store.list) do
        if v.id == id then
            replaced = true
            if value then list[#list+1] = value end
        else list[#list+1] = v end
    end
    if id then assert(replaced, "该动作已删除。")
    else
        assert(value, "未选中动作。")
        list[#list+1], nextId = value, nextId+1
    end
    assert(store.etag or not store.file:query_exists(nil), "另一窗口已保存动作。请重新打开管理器再试。")
    local etag, reason = store.file:replace_contents(serialize(nextId,list),store.etag,false,Gio.FileCreateFlags.NONE,nil)
    assert(etag,"动作保存失败。若已在另一个窗口修改，请重新打开管理器。"..tostring(reason or ""))
    store.list, store.nextId, store.etag = list, nextId, etag
    return value
end
return library

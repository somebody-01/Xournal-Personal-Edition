-- 这里的动作复用 Xournal++ 1.3 的公开接口。预设和动作使用同一快捷键编辑器。
local actions = {}
local function add(id, name, run)
    actions[#actions + 1] = {id = id, name = name, run = run, optional = true}
end
local function command(id, name)
    add(id, name, function() app.activateAction(id) end)
end
local function tool(id, name)
    add("select-" .. id, name, function()
        app.changeActionState("select-tool", app.C["Tool_" .. id])
    end)
end
command("undo", "撤销")
command("redo", "重做")
command("save", "保存")
command("zoom-in", "放大")
command("zoom-out", "缩小")
command("zoom-fit", "适合页面宽度")
command("goto-previous", "上一页")
command("goto-next", "下一页")
command("new-page-after", "在后面插入页")
tool("eraser", "橡皮擦")
tool("selectRect", "矩形选择")
tool("selectRegion", "套索选择")
tool("hand", "抓手")
for _, item in ipairs({
    {"line", "画直线"}, {"ellipse", "画椭圆"}, {"rectangle", "画矩形"},
    {"arrow", "画箭头"}, {"spline", "画样条/多边形"}, {"coordinate-system", "画坐标轴"}
}) do
    local id = "tool-draw-" .. item[1]
    add(id, item[2], function() app.changeActionState(id, true) end)
end
return actions

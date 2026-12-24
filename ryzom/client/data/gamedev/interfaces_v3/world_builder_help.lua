-- The world builder's help: a window over the panels with a short guide and every key and mouse action the builder takes
-- (CWorldBuilder::handleEvent, mouseButton, openContextMenu, WorldBuilder:gripAt). world_builder.lua loads before it.

local T, clamp = WorldBuilder.text, WorldBuilder.clamp

local Help = "ui:interface:world_builder_help"

-- what stays free over and under the window on a low screen
local HelpMargin = 10
-- the width of the column with the keys, and of the one with the guide's numbers
local KeyColumn, NumberColumn = 170, 16

-- A block of the help. The first line of its text is the heading, each line after it a row of two columns, with " = "
-- between them.
local function blockHtml(key, width)
	local html = ""
	for line in T(key):gmatch("[^\n]+") do
		local left, right = line:match("^(.-) = (.+)$")
		if left then
			html = html.."<tr><td width='"..width.."' valign='top'><font color='#ffd79a'>"..left.."</font></td><td valign='top'>"..right.."</td></tr>"
		else
			html = html.."<tr><td colspan='2' height='24' valign='bottom'><strong>"..line.."</strong></td></tr>"
		end
	end
	return "<table width='100%' cellspacing='0' cellpadding='2'>"..html.."</table>"
end

local function helpHtml()
	local html = blockHtml("uiWbHelpGuide", NumberColumn)..blockHtml("uiWbHelpSelect", KeyColumn)..
		blockHtml("uiWbHelpMove", KeyColumn)..blockHtml("uiWbHelpView", KeyColumn)
	-- players keep the game camera
	if worldBuilderAllows("OpenAnywhere") then
		html = html..blockHtml("uiWbHelpCamera", KeyColumn)
	end
	html = html..blockHtml("uiWbHelpEdit", KeyColumn)..blockHtml("uiWbHelpWindows", KeyColumn)
	-- the keys a player's scene leaves to the game while nothing is selected (CWorldBuilder::handleEvent)
	if getDbProp("UI:TEMP:WORLD_BUILDER:PLAYER_SCENE") == 1 then
		html = html..blockHtml("uiWbHelpPlayer", KeyColumn)
	end
	return html
end

-- in the middle of the screen or where it was dragged to, never past the screen's edges
function WorldBuilder:layoutHelp()
	local help = getUI(Help)
	-- a hidden group reads w and h 0
	if not help.active then
		return
	end
	local screen = getUI("ui:interface")
	-- the xml's height is the one of a screen with room for it
	self.helpHeight = self.helpHeight or help.h
	help.h = math.min(self.helpHeight, screen.h - 2 * HelpMargin)
	local x, y = math.floor((screen.w - help.w) / 2), math.floor((screen.h - help.h) / 2)
	help.x, help.y = clamp(help.x, -x, x), clamp(help.y, -y, y)
end

function WorldBuilder:toggleHelp()
	local help = getUI(Help)
	help.active = not help.active
	if help.active then
		self:layoutHelp()
		getUI(Help..":content:text"):renderHtml(helpHtml())
		-- from the top: a list laid out while its window has no size starts scrolled down
		getUI(Help..":content:text:text_list").ofsy = 0
		setTopWindow(help)
	end
end

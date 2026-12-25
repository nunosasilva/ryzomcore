# The XML/Lua interface: how to make a window

How the client interface is described, and how to write a complete window. The files are in `ryzom/client/data/gamedev/interfaces_v3`, the engine in `nel/src/gui`, the parts specific to Ryzom in `ryzom/client/src/interface_v3`.

| Page | Content |
|---|---|
| [boxes.md](boxes.md) | `vbox`, `hbox`, `grid`: a window without any position, the frames, the styles of a page. |
| [api.md](api.md) | `<api>`: data of ryzom-openapi in a window, the links, the bbCode and the emojis of the players. |
| [elements.md](elements.md) | Every view, ctrl and group: attributes, defaults, required children, Lua properties. |
| [widgets.md](widgets.md) | The ready-made styles and templates, with their parameters. |
| [action-handlers.md](action-handlers.md) | What a click can run, and the procedures. |
| [expressions.md](expressions.md) | Expressions, links, database. |
| [lua.md](lua.md) | Lua access to the elements, creation at runtime, all the functions. |
| [profile-window.md](profile-window.md) | The profile of a player: a window made of boxes and `<api>`, the model to follow. |

Everything here was read in the code. The example window below was checked by a script (valid XML; known types, attributes, styles, templates, parameters and handlers), **not displayed in the client**.

## Concepts

- **view**: displays (text, bitmap). **ctrl**: reacts to the mouse (button, scroll bar). **group**: holds the others (container, list, edit box).
- **id**: `ui:interface:my_window:content:ok`: the ids of the parents, joined by `:`. The window is a child of the root `ui:interface`.
- **window**: a `container` under the root, declared by `<tree node="my_window"/>`; or a `modal`, which needs no `tree`.
- **database**: a tree of values (`UI:SAVE:...`) shared by the client, the XML and Lua. A **link** copies an expression of these values into a property each time they change.
- **action handler**: a named function of the client run by an event. `lua` runs Lua code.

## Loading

The client reads the files of `XMLInterfaceFiles` (`ryzom/client/client_default.cfg`), in their order, and joins them in a single document. Then:

1. first pass: `<if flags>`, `define`, `style`, `template`, `options`;
2. second pass, in the order of the document: `group`, `instance`, `link`, `variable`, `proc`, `lua`, `tree`...

So a template can be used before the place where it is written. A `define` or a `style` cannot: it must be written **before** its use, in the same file or in an earlier one. A `link`, a scroll bar `target` or a `tree` must also come **after** the element it names.

Other lists: `XMLLoginInterfaceFiles` (login), `XMLOutGameInterfaceFiles` (character selection), `XMLR2EDInterfaceFiles` (Ring editor).

To add a window: create `my_window.xml` and `my_window.lua` in `interfaces_v3`, then add `"my_window.xml"` to `XMLInterfaceFiles` after `widgets.xml`. The Lua file is loaded by the XML.

## Position and size

For a new window, use the [boxes](boxes.md): they place their children themselves, nothing below is needed inside them. This part is for the outer box, and for the windows already written.

```
posref="TL TL" x="8" y="-8"          top left corner of the parent, 8 pixels inside
posref="TR TL" posparent="ok" x="4"  to the right of the element "ok"
posref="BL TL" posparent="title"     just under "title"
sizeref="w" w="-16" h="20"           width of the parent minus 16, height 20
sizeref="wh" w="0" h="0"             same size as the parent
```

- The first hotspot is on the reference, the second on the element.
- **y goes up**: going down is negative.
- Without `w`/`h`, the size of the parent is taken as a number: always write `w="0"` with `sizeref="w"`.
- A window (container under the root) ignores the hotspots of `posref`: `x` is its left edge, `y` the height of its **top** edge above the bottom of the screen, so positive. It is then kept inside the screen.
- A group that follows its content: `child_resize_h="true"`, a margin in `child_resize_hmargin`.

## A complete window

A resizable window with a text field, a check box saved with the interface, a scrolling list filled by Lua and two buttons. A click on a line removes it.

`my_window.xml`:

```xml
<interface_config>

	<root id="interface" x="0" y="0" w="800" h="600" active="true" />

	<variable entry="UI:SAVE:MY_WINDOW:DETAILS" type="sint32" value="1" />

	<lua file="my_window.lua" />

	<!-- a line of the list, created from Lua: keep="true" is required -->
	<template name="my_window_line" keep="true" id="">
		<group id="#id" sizeref="w" w="0" h="16">
			<ctrl type="button" id="bg" button_type="push_button" posref="TL TL" sizeref="wh" w="0" h="0" scale="true"
				tx_normal="blank.tga" tx_pushed="blank.tga" tx_over="blank.tga"
				color="0 0 0 0" col_pushed="255 255 255 60" col_over="255 255 255 30"
				onclick_l="lua" params_l="MyWindow:onLine('#id')" />
			<!-- localize="false": the text of a player must not be translated when it starts with "ui" -->
			<view type="text" id="text" posref="ML ML" x="4" y="0" fontsize="12" shadow="true" localize="false" />
			<view type="text" id="details" posref="MR MR" x="-4" y="0" fontsize="10" color="255 255 255 160" hardtext="" />
		</group>
	</template>

	<group type="container" id="my_window" title="My window"
		x="200" y="600" w="320" h="260"
		pop_min_w="260" pop_max_w="600" pop_min_h="180" pop_max_h="800"
		header_color="UI:SAVE:WIN:COLORS:COM" global_color="false"
		movable="true" resizer="true" openable="false" opened="true"
		active="false" savable="true" escapable="true" help_button="false"
		on_active="lua" on_active_params="MyWindow:onActive()">

		<group id="header_closed" posref="TL TL" x="0" y="0" w="0" h="16" />
		<group id="header_opened" posref="TL TL" x="0" y="0" w="0" h="16"
			group_onclick_r="active_menu" group_params_r="menu=ui:interface:base_menu_with_color" />

		<group id="content" posref="TL TL" x="0" y="0" w="0" h="0">

			<!-- text field: the edit box is add:eb -->
			<instance template="edit_box_widget" id="add" posref="TL TL" x="8" y="-8" sizeref="w" w="-80"
				prompt="" onenter="lua" params="MyWindow:onAdd()" onchange="" onchange_params="" max_num_chars="40" />
			<ctrl style="text_button_16" id="add_button" posref="TR TR" x="-8" y="-8"
				hardtext="Add" onclick_l="lua" params_l="MyWindow:onAdd()" />

			<instance template="check_box" id="details" posref="TL TL" x="8" y="-34"
				dblink="UI:SAVE:MY_WINDOW:DETAILS" hardtext="Show the details" />

			<!-- scrolling list: "area" gives the visible size, the list takes the same size and scrolls inside -->
			<group id="area" posref="TL TL" x="8" y="-56" sizeref="wh" w="-24" h="-92" />
			<instance template="inner_thin_border" posparent="area" />
			<group type="list" id="lines" posref="TL TL" posparent="area" x="0" y="0" sizeref="wh" w="0" h="0"
				space="0" maxelements="200" />
			<ctrl style="skin_scroll" id="scroll" posref="TR TL" posparent="area" x="4" y="0" align="T" target="lines" />

			<view type="text" id="count" posref="BL BL" x="8" y="12" fontsize="10" shadow="true" hardtext="" />
			<ctrl style="text_button_16" id="clear" posref="BR BR" x="-8" y="8"
				hardtext="Clear" onclick_l="lua" params_l="MyWindow:clear()" />

			<!-- run again at each change of the value -->
			<link expr="depends(@UI:SAVE:MY_WINDOW:DETAILS)" action="lua" params="MyWindow:refresh()" />
		</group>
	</group>

	<!-- without it the container is never displayed -->
	<tree node="my_window" />

</interface_config>
```

`my_window.lua`:

```lua
if MyWindow == nil then
	MyWindow = {
		id = "ui:interface:my_window",
		items = {},
		nextId = 1
	}
end

function MyWindow:content()
	return getUI(self.id .. ":content", false)
end

function MyWindow:onActive()
	self:refresh()
end

function MyWindow:onAdd()
	local content = self:content()
	if content == nil then return end
	local box = content:find("add").eb
	local text = box.input_string
	if text == "" then return end
	table.insert(self.items, { id = "line_" .. self.nextId, text = text })
	self.nextId = self.nextId + 1
	box.input_string = ""
	self:refresh()
end

function MyWindow:onLine(id)
	for i, item in ipairs(self.items) do
		if item.id == id then
			table.remove(self.items, i)
			break
		end
	end
	self:refresh()
end

function MyWindow:clear()
	self.items = {}
	self:refresh()
end

function MyWindow:refresh()
	local content = self:content()
	if content == nil then return end
	local list = content:find("lines")
	local details = getDbProp("UI:SAVE:MY_WINDOW:DETAILS") == 1
	list:clear()
	for i, item in ipairs(self.items) do
		local line = createGroupInstance("my_window_line", list.id, {
			id = item.id
		})
		if line ~= nil then
			-- a text typed by the player is set here, not given to the template as "hardtext",
			-- which always translates a text that starts with "ui"
			line:find("text").text = item.text
			line:find("details").text = details and tostring(i) or ""
			list:addChild(line)
		end
	end
	content:find("count").text = #self.items .. " lines"
end
```

To open it: handler `show_hide` with `params_l="my_window"`, or `getUI("ui:interface:my_window").active = true`.

## Recipes

**Tabs.** The ids `tab0`, `tab1`... without a gap, one group for each:

```xml
<group type="tab" id="tabs" posref="TL TL" x="0" y="-4" h="24" child_resize_w="true">
	<ctrl style="tab_button_new" id="tab0" posref="TL TL" group="page_a" hardtext="First" />
	<ctrl style="tab_button_new" id="tab1" posparent="tab0" group="page_b" hardtext="Second" />
</group>
<group id="page_a" posref="TL TL" y="-28" sizeref="wh" w="0" h="-28" />
<group id="page_b" posref="TL TL" y="-28" sizeref="wh" w="0" h="-28" />
```

**Combo box.** In Lua: `combo.selection`, `combo:resetTexts()`, `combo:addText("...")`.

```xml
<group type="combo_box" id="choice" posref="TL TL" w="120" h="20" linked_to_db="false"
	on_change="lua" on_change_params="MyWindow:onChoice(getUICaller().selection)">
	<instance template="combo_box_def1" />
	<combo_text name="First" />
	<combo_text name="Second" />
</group>
```

**Menu.** Under the root, opened by `onclick_r="active_menu" params_r="menu=ui:interface:my_menu"`:

```xml
<group type="menu" id="my_menu" extends="base_menu">
	<action id="add" name="Add" handler="lua" params="MyWindow:onAdd()" />
	<separator id="s1" />
	<action id="clear" name="Clear" handler="lua" params="MyWindow:clear()" cond="gt(@UI:VARIABLES:MY_COUNT,0)" />
</group>
```

**Dialog.** Under the root, opened by `onclick_l="enter_modal" params_l="group=ui:interface:my_dialog"`:

```xml
<group type="modal" id="my_dialog" mouse_pos="false" exit_click_out="true" escapable="true" posref="MM MM"
	w="250" child_resize_h="true" child_resize_hmargin="46" options="skin_modal">
	<view type="text" id="text" posref="TL TL" x="8" y="-12" w="0" h="0" line_maxw="234" multi_line="true" hardtext="Are you sure?" />
	<ctrl style="button_ok" posref="BM BM" x="0" y="8" onclick_l="leave_modal" hardtext="uittOK" avoid_resize_parent="true" />
</group>
```

For a simple question, `validMessageBox` in Lua is enough.

**Value of the database.** `<view type="text_number" value="UI:VARIABLES:MY_COUNT"/>`, `<view type="bar" value=".." range=".."/>`, or a `<link>` to any property.

## Reuse: style, template, define

- `<define id="my_color" value="255 200 0 255"/>`, used as `%my_color` in any attribute.
- `<style style="my_text" type="text" fontsize="12" shadow="true"/>`: default attributes, taken by `<view style="my_text" .../>`.
- `<template name="my_part" id="" text="Default">...#text...</template>` and `<instance template="my_part" id="a" text="Hello"/>`: `#text` is replaced by the value of the instance, else by the default. A parameter used without a value in either makes the instance fail.
- `<vector template="my_part" _size="5" id="slot$i" _firstpos="TL TL" _nextpos="TR TL" .../>`: numbered instances, `$i` is replaced by the index.

## Texts

An attribute `hardtext`, `title`, `tooltip` or `name` that starts with `ui` is a translation key, looked up in the language files (not in this repository). An unknown key displays an error text: use plain text while you write the window, then keys.

## Pitfalls

- An unknown attribute is ignored without a message; an unknown group `type` gives a plain group.
- An element without `id`, or with the id of a sibling, is refused with a line in the log; inside a group, **the siblings after it are not read**.
- A container without `<tree>` is not displayed. `opened` is `false` by default: with `openable="false"` the content stays hidden.
- An error in a Lua file loaded by the XML stops the client at start.
- `onclick_l` of a `tab_button` does not replace the change of tab, it runs after it.
- A property name hides a child with the same id in Lua: a child `x`, `active` or `left_click` of a group is not reached by `content.x`. Use `find`, or another id.
- In a list, use `addChild`/`delChild`, not `addGroup`/`delGroup`.
- Do not write in `SERVER:` nor `LOCAL:`.

## Testing

With `AllowDebugLua = 1;` in `client.cfg`, the client accepts `/luaReload` (all the Lua files again, not the XML) and `/luaScript <code>`, as `/luaScript runAH(nil, 'show', 'my_window')`: with single quotes, the command line removes the double quotes at the start of a word. `/ah show my_window` does the same, only in a client built with `FINAL_VERSION=OFF` (it is `ON` by default). A change in the XML needs a restart. `client.log` holds the parser messages.

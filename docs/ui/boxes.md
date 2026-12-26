# Boxes: windows without any position

`<group type="vbox">` puts its children one below the other, `<group type="hbox">` side by side, `<group type="grid">` in columns. No `x`, `y`, `posref` nor `posparent` is written: adding, removing or hiding an element moves the others. Use them for any new window; read [README.md](README.md) first for the rest of the XML.

```xml
<group id="content" posref="TL TL" x="0" y="0" w="0" h="0">
	<group type="vbox" id="page" h="100%" margin="8" space="8" expand="body">
		<group type="hbox" id="head" style="header" expand="name">
			<view type="bitmap" id="picture" w="64" h="64" scale="true" texture="my_picture.tga" />
			<view type="text" id="name" style="header_title" auto_clamp="true" hardtext="A name" />
		</group>
		<group type="vbox" id="body" frame="thin" margin="6" scroll="true">
			<group type="grid" id="infos" columns="2" expand="2" space="6" skip_empty="true">
				<view type="text" id="label_race" style="line_label" hardtext="Race" />
				<view type="text" id="race" style="line_value" hardtext="Fyros" />
			</group>
		</group>
	</group>
</group>
```

The profile window is made this way: [profile-window.md](profile-window.md). The window editor Vitrail draws them without the client, with the code of `pynel/interface` (branch `ryzom/pynel`, `docs/interface.md`).

## Attributes

| Attribute | Value | Default |
|---|---|---|
| `w`, `h` | pixels, or `%` of the inside of the parent box | width of the slot, height of the content |
| `space` | pixels between two children (`grid`: lines and columns) | 0 |
| `margin` | pixels around the content, inside the frame | 0 |
| `expand` | the child that takes what is left: its `id`, in height in a `vbox`, in width in a `hbox`; the number of the column in a `grid`, from 1 | none |
| `align` | `left`, `center`, `right` | `left` |
| `valign` | `top`, `middle`, `bottom` | `top` |
| `scroll` | `true`: bar on the left and mouse wheel, when the content is higher than the box | `false` |
| `frame` | `thin`, `window`, `relief`, `line`, `raised`, `header` | none |
| `frame_color` | `R G B A`, or the database path of a colour | interface colour of the player |
| `bgcolor` | `R G B A`, or the database path of a colour; replaces the background of the frame | none |
| `separator` | `true`: a line between the children | `false` |
| `columns` | `grid`: number of columns, filled in the order of the children | 2 |
| `skip_empty` | `true`: a box without any visible child is hidden, even with a frame or a background; in a `grid`, a line is also hidden when one of its cells is hidden | `false` |

The children may be any element: views, ctrls, groups, instances of templates, other boxes. On a child, `w` and `h` are pixels or `%`, and `x`, `y`, `posref`, `posparent`, `sizeref`, `sizeparent` have no effect: another value than the neutral one gives a line in the log. Only the outer box is placed as any group, at the top left corner of its parent by default.

A box has the other attributes of a group, `active` and `group_onclick_l` for example. From Lua, `active` shows and hides a child, `box:addGroup(...)` adds one with its size in pixels, and the box is laid out again.

## Rules

- A box, an edit box, an HTML block and an `emoji_text` take the width of their slot; a text, a picture and a button keep their own.
- In a `hbox` and a `grid`, a column has the width of its content. Without `expand`, what has no width of its own shares what is left: edit boxes, HTML blocks, `emoji_text`, any group without `w` that is not a box. When it is too narrow, the columns go down to their least width, then the last ones are cut.
- Nothing is bigger than its slot: `w` and `h` are brought down, what goes over is cut, or scrolls with `scroll`.
- `expand` in a `vbox` and a `h` in percents need a parent whose height is known: a `h`, or being the `expand` child itself. If not, the log says so and the box keeps the height of its content.
- In a `vbox` with `scroll`, `expand` takes what is left while the whole content is seen; once it scrolls, the child has the height of its own content.
- A hidden child takes no place, and no space around it. The same goes for a box that has nothing to show: no visible child, frame, background nor height (with `skip_empty`, no visible child nor height). The `expand` child is the exception: empty, it still pushes the others away.
- In a `grid`, a hidden cell stays empty, a line without any visible cell is gone. A column that has no child does not exist, even when `expand` names it.
- `valign` of a `grid` places each cell in its line, and the lines in the height of the box.
- A long text goes to the next line with `multi_line="true"`, and is cut with `auto_clamp="true"`.
- A picture and a button without text have the size of their texture; `w` and `h` replace it with `scale="true"` only.
- A group that is not a box has the height of its content.

## Frames

| Name | Textures | Pixels on each side |
|---|---|---|
| `thin` | `w_box_*`, as `inner_thin_border` | 4 |
| `window` | `skin_modal_*`, as a dialog | 4 |
| `raised` | `w_l0_*`, as `inner_thick_border` | 4 |
| `relief` | grey lines, as `frame_widget` | 1 |
| `line` | white lines, never tinted | 1 |
| `header` | `box_header_border` repeated at the top and at the bottom, `box_header_back`; never tinted | 13 above and under, 0 on the sides |

`box_header_border` and `box_header_back` are in ryzom-data (`assets_src/interfaces`): they are seen only when the texture atlas of the interface was built with them. The separator is `w_line_hor` or `w_line_ver`, 2 pixels, with `space` on both sides.

## Styles of a page

In `widgets.xml`, the same look in every window. The element gives its own `type`, except for `edit_button`.

| Style | On | Look |
|---|---|---|
| `header` | a box | frame `header`: the top of a page, with the picture and the name |
| `header_title`, `header_subtitle` | a text or an `emoji_text` | light blue 16 bold, orange 12 |
| `note` | a box | parchment, black text, without any place when it is empty |
| `note_text` | a text or an `emoji_text` | text of a `note` |
| `line_label`, `line_value` | a text or an `emoji_text` | the two columns of a `grid`: light blue, orange |
| `edit_button` | a ctrl | feather of 16 pixels: opens what changes the text on its right |

`<instance template="emoji_button" field="my_field"/>` opens the emoji picker for the edit box `my_field`, in the same box or in one around it.

## Code

- `nel/src/gui/box_layout.cpp`: the layout, without any element of the interface; tests in `nel/tools/nel_unit_test/ut_gui_box_layout.test.cpp` (target `nel_gui_test`, with `WITH_GUI`).
- `box_widget.cpp`: the size of a text, a picture, a group. `box_frame.cpp`: the frames. `group_box.cpp`: the three elements, their attributes, the scroll bar.
- `CInterfaceGroup::onChildParsed`: a group is told when a child has read its place in the XML.

The outer box places everything inside it each time the coordinates are computed, so at each change, not at each frame.

## Limits

- The child of a `grid` has one cell: no cell over several columns.
- The bar scrolls in height only. It is always on the left, with the colour of the interface.
- `w` and `h` written from Lua on a box or on a child read in its XML have no effect: they are attributes of the XML.
- An edit box keeps the height of its text.
- A window that takes the height of its content needs its box without `h`, `expand` nor `scroll`.

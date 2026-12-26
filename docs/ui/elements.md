# Elements: views, ctrls and groups

Every type usable in the XML of the interface, with its attributes. Read [README.md](README.md) first. Generated from the `parse` functions and the `REFLECT_*` blocks of `nel/src/gui`, `nel/include/nel/gui` and `ryzom/client/src/interface_v3`, then completed by hand. An empty default means none, or one that depends on the code. An empty meaning means that the name says it, or that it was not studied: read the class.

The attributes are the ones **read by the code**. An unknown attribute is ignored without a message. Some are still written in the files of `interfaces_v3` and do nothing: `line_at_bottom`, `open_button`, `force_open_out`, `title_bar_open`, `global_color_over` and `min_h` on a container, `resize` on a bitmap, `min_height`/`max_height` on a `scroll_text`, `case` on a text, `inherit_gc_alpha` on a group.

Types: *bool* `true`/`false`; *color* `"R G B A"` from 0 to 255, or a define `%name`; *action handler* the name of a handler, its parameters in the attribute of the next line; *database path* like `UI:SAVE:MY_WINDOW:VALUE`.

Lua properties are read and written on the element (`elem.x = 10`). Bases are not repeated: a `text_button` has its own attributes, then the ones of any button, of every ctrl and of every element. The Lua properties too.

## Attributes shared by all

### Every element

Hotspots: `TL TM TR ML MM MR BL BM BR` (top/middle/bottom, left/middle/right).

| Attribute | Type | Default | Meaning |
|---|---|---|---|
| `id` | text |  | **Required.** Unique among its siblings. The full id is `<parent id>:<id>`. |
| `active` | bool | true | Shown or hidden. |
| `x` | number | 0 | Offset in pixels, positive to the right. |
| `y` | number | 0 | Offset in pixels, positive **up**: a negative y goes down. |
| `w` | number | parent's w | Width in pixels, or a delta when `sizeref` holds `w`. Defaults to the **parent width**: write `w="0"` with `sizeref="w"`. |
| `h` | number | parent's h | Same as `w` for the height. |
| `posref` | hotspot | BL BL | `"<hotspot of the reference> <hotspot of the element>"`: the two points that are put together, then moved by `x`,`y`. |
| `posparent` | text |  | Element the position is relative to: `parent` (default), or the id of an element **inside the same parent** (`button`, `box:title`). A full `ui:...` id does not work. |
| `sizeparent` | text |  | Same for the size. Default: `posparent`, else the parent. |
| `sizeref` | text | none | `w`, `h`, `wh`: the size is the one of the reference **plus** `w`/`h`. A digit after the letter gives tenths: `w5` is half. |
| `global_color` | bool |  | Multiplied by the global interface colour of the player. |
| `render_layer` | number |  | Drawing order inside the window: higher is over. |
| `avoid_resize_parent` | bool |  | Ignored when the parent computes its size from its children. |

Lua properties: `active` bool, `global_color` bool, `x` int, `y` int, `w` int, `h` int, `x_real` int (read only), `y_real` int (read only), `w_real` int (read only), `h_real` int (read only), `id` string (read only), `sizeref` string, `posparent` string.

Lua methods: `updateCoords()`, `invalidateCoords()`, `invalidateContent()`, `center()`, `setPosRef(string)`, `setParentPos(element)`.

### Every ctrl and group

| Attribute | Type | Default | Meaning |
|---|---|---|---|
| `tooltip_i18n` | text |  | Translation key, always translated. Replaces `tooltip`. |
| `tooltip` | text |  | Text of the tooltip; translated when it starts with `ui`. |
| `on_tooltip` | text |  | Action handler run to build the tooltip. |
| `on_tooltip_params` | text |  | Its parameters. |
| `tooltip_parent` | text | ctrl | What the tooltip is attached to: `ctrl`, `mouse`, `win`, `special`. |
| `tooltip_special_parent` | hotspot |  | Id of the element for `tooltip_parent="special"`. |
| `tooltip_posref` | hotspot |  | Hotspots of the tooltip, or `auto`. |
| `tooltip_posref_alt` | hotspot |  | Second choice when the first one does not fit. |
| `instant_help` | bool | true | Tooltip shown at once. |

Lua properties: `tooltip` string.

Lua methods: `setTooltipUtf8(string)`.

### Every group

| Attribute | Type | Default | Meaning |
|---|---|---|---|
| `on_active` | action handler |  | Run when the group is shown. |
| `on_active_params` | handler params |  |  |
| `on_deactive` | action handler |  | Run when the group is hidden. |
| `on_deactive_params` | handler params |  |  |
| `group_onclick_r` | action handler |  | Right click in the group. |
| `group_params_r` | handler params |  |  |
| `group_onclick_l` | action handler |  | Left click in the group. |
| `group_params_l` | handler params |  |  |
| `on_enter` | action handler |  | Enter key (windows and modals). |
| `on_enter_params` | handler params |  |  |
| `on_escape` | action handler |  | Escape key, before the window is hidden. |
| `on_escape_params` | handler params |  |  |
| `overlappable` | bool | true | The window can be placed over others. |
| `escapable` | bool | false | Escape hides the window. |
| `child_resize_w` | bool | false | Width computed from the children. |
| `child_resize_h` | bool | false | Height computed from the children. |
| `child_resize_wmargin` | number | 0 | Added to the computed width. |
| `child_resize_hmargin` | number | 0 | Added to the computed height. |
| `max_w` | number | no limit | Displayed width when the content is larger (scrolling). |
| `max_h` | number | no limit | Displayed height when the content is taller (scrolling). |
| `max_sizeref` | text |  | `sizeref` for `max_w`/`max_h`. |
| `max_sizeparent` | text |  | Reference of `max_sizeref`. |
| `win_priority` | number | normal | 0 (world space) to 5 (highest); use `%win_priority_*`. |
| `use_cursor` | bool | true | The mouse pointer is shown over the group. |
| `lua_class` | text |  | Lua class associated with the group. |

Lua properties: `left_click` string, `right_click` string, `left_click_params` string, `right_click_params` string, `on_active` string, `on_active_params` string, `on_deactive` string, `on_deactive_params` string, `on_enter` string, `on_enter_params` string, `on_escape` string, `on_escape_params` string, `ofsx` int, `ofsy` int, `child_resize_w` bool, `child_resize_wmargin` int, `child_resize_h` bool, `child_resize_hmargin` int, `max_sizeref` string, `max_w` int, `max_h` int, `max_w_real` int (read only), `max_h_real` int (read only).

Lua methods: `find(string)`, `deleteLUAEnvTable(boolean)`, `getEnclosingContainer()`, `addGroup(element)`, `delGroup(element)`, `getNumGroups()`, `getGroup(number)`, `dumpSize()`, `dumpEltsOrder()`, `dumpGroups()`.

## Views

Display only: no mouse event. Node `<view type="...">`.

### text

Class `CViewText`, takes the common attributes. Uses in `interfaces_v3`: 1084.

The size comes from the text: `w`/`h` are not used to cut it (see `line_maxw`, `auto_clamp`).

| Attribute | Type | Default | Meaning |
|---|---|---|---|
| `localize` | bool |  | Translate a text that starts with `ui`. |
| `color` | color | 255 255 255 255 | Colour, normal state. |
| `global_color` | bool |  | Multiplied by the global interface colour of the player. |
| `fontsize` | number | 12 (+ the font size option) |  |
| `fontsize_coef` | bool | true | Apply the font size option of the player. |
| `fontweight` | one of: bold | normal | `bold`. |
| `fontstyle` | one of: oblique | normal | `oblique`. |
| `shadow` | bool | false |  |
| `shadow_outline` | bool | false | Outline instead of a shadow. |
| `shadow_color` | color | 0 0 0 255 |  |
| `shadow_x` | number | 1 |  |
| `shadow_y` | number | 1 |  |
| `multi_line` | bool | false | Several lines, cut at the width. |
| `justification` | one of: clip_word, dont_clip_word, justified, centered | clip_word | `clip_word`, `dont_clip_word`, `justified`. |
| `line_maxw` | number | no limit | Maximum width of a line. |
| `multi_line_space` | number | 8 | Pixels between the lines. |
| `multi_line_maxw_only` | bool | false | Use only `line_maxw`, not the width of the parent. |
| `multi_max_line` | number | 0 | 0: no limit. |
| `multi_min_line` | number | 0 |  |
| `underlined` | bool | false |  |
| `strikethrough` | bool | false |  |
| `case_mode` | number | 0 | 0 as is, 1 lower, 2 upper, 3 first letter of the string, 4 of each sentence, 5 of each word; use `%case_*`. |
| `over_extend_view_text` | bool | false | Text too long: whole text shown in a tooltip. |
| `over_extend_parent_rect` | bool | false |  |
| `auto_clamp` | bool | false | Cut with "..." at the width of the parent. |
| `clamp_right` | bool | true | Cut the end (false: the start). |
| `auto_clamp_offset` | number | 0 |  |
| `continuous_update` | bool |  |  |
| `sizing_chars` | text |  |  |
| `sizing_fallback` | text |  |  |
| `hardtext` | text |  | Text; translated when it starts with `ui`. |
| `hardtext_format` | text |  | Text with colour tags `@{RGBA}`. |

Lua properties: `localize` bool, `hardtext` string, `text` string, `text_format` string, `text_single_line_format` string, `color` string, `color_rgba` rgba, `alpha` int, `overExtendViewText` bool, `overExtendViewTextUseParentRect` bool.

Lua methods: `setLineMaxW(arg1)`.

### bitmap

Class `CViewBitmap`, takes the common attributes. Uses in `interfaces_v3`: 1467.

| Attribute | Type | Default | Meaning |
|---|---|---|---|
| `color` | color | 255 255 255 255 | Colour, normal state. |
| `txtoffsetx` | number | 0 | Part of the texture to use, with the next three. |
| `txtoffsety` | number | 0 |  |
| `txtwidth` | number | -1 |  |
| `txtheight` | number | -1 |  |
| `texture` | texture |  | File name of the texture. |
| `scale` | bool | false | Texture stretched to `w` x `h`. Without it the element takes the size of the texture. |
| `rot` | number | 0 | Rotation, 0 to 3 quarter turns. |
| `flip` | bool | false | Mirror. |
| `tile` | bool | false | Texture repeated. |
| `align` | text |  |  |
| `inherit_gc_alpha` | bool |  | Takes the transparency of the container. |
| `keep_ratio` | bool | false | With `scale`: the texture keeps its proportions, in the middle of `w` x `h`. |
| `placeholder` | text | web_del.tga | For a `texture` that is a web address: shown while it is downloaded, and when it cannot be. A texture, or a web address, used only once it is in the cache. |

Lua properties: `color` string, `color_as_int` int, `color_rgba` rgba, `alpha` int, `texture` string, `scale` bool.

### text_id

Class `CViewTextID`, takes the attributes of `text`. Uses in `interfaces_v3`: 41.

| Attribute | Type | Default | Meaning |
|---|---|---|---|
| `textid` | database path |  | Database path or id of the server string. |
| `dynamic_string` | bool | true |  |
| `format_taged` | bool | false | The text holds colour tags. |

Lua properties: `textid` int, `textid_dblink` string.

### text_number

Class `CDBViewNumber`, takes the attributes of `text`. Uses in `interfaces_v3`: 51.

| Attribute | Type | Default | Meaning |
|---|---|---|---|
| `value` | database path |  | **Required**, starts with `SERVER:`, `LOCAL:` or `UI:`. |
| `positive` | bool | false | Nothing displayed under 0. |
| `format` | bool | false | Thousands separators. |
| `divisor` | number | 1 |  |
| `modulo` | number | 0 |  |
| `suffix` | text |  |  |
| `prefix` | text |  |  |

### text_quantity

Class `CDBViewQuantity`, takes the attributes of `text`. Uses in `interfaces_v3`: 1.

| Attribute | Type | Default | Meaning |
|---|---|---|---|
| `value` | database path |  | **Required.** |
| `valuemax` | database path |  | **Required.** |
| `emptytext` | text |  | Text when there is no value. |

### bar

Class `CDBViewBar`, takes the attributes of `bitmap`. Uses in `interfaces_v3`: 13.

| Attribute | Type | Default | Meaning |
|---|---|---|---|
| `color_negative` | color | 0 0 0 0 |  |
| `mini` | bool |  | Thin bar. |
| `ultra_mini` | bool |  | Thinner bar. |
| `mini_thick` | bool |  |  |
| `range` | number or database path |  | Value of a full bar. |
| `value` | number or database path |  |  |
| `reference` | number or database path |  | Origin of the bar. |

Lua properties: `value` int, `range` int, `reference` int, `value_dblink` string, `range_dblink` string, `reference_dblink` string.

### bar3

Class `CDBViewBar3`, takes the attributes of `bitmap`. Uses in `interfaces_v3`: 5.

| Attribute | Type | Default | Meaning |
|---|---|---|---|
| `color1` | color |  |  |
| `color2` | color |  |  |
| `color3` | color |  |  |
| `color1_negative` | color |  |  |
| `color2_negative` | color |  |  |
| `color3_negative` | color |  |  |
| `mini` | bool |  | Thin bar. |
| `value1` | number or database path |  |  |
| `value2` | number or database path |  |  |
| `value3` | number or database path |  |  |
| `range1` | number or database path |  |  |
| `range2` | number or database path |  |  |
| `range3` | number or database path |  |  |

Lua properties: `value1` int, `value2` int, `value3` int, `range1` int, `range2` int, `range3` int.

### digit

Class `CDBViewDigit`, takes the common attributes. Uses in `interfaces_v3`: 0.

| Attribute | Type | Default | Meaning |
|---|---|---|---|
| `value` | database path |  | **Required.** |
| `numdigit` | number | 2 | 1 to 10. |
| `wspace` | number | -1 |  |
| `color` | color | 255 255 255 255 | Colour, normal state. |

### bitmap_combo

Class `CViewBitmapCombo`, takes the common attributes. Uses in `interfaces_v3`: 0.

| Attribute | Type | Default | Meaning |
|---|---|---|---|
| `tx_normal` | text |  | Texture, normal state. |
| `tx_over` | text |  | Texture drawn over it when the mouse is on it. |
| `tx_pushed` | text |  | Texture, pushed state. |
| `col_normal` | text |  |  |
| `col_over` | text |  | Colour, mouse over. |
| `col_pushed` | text |  | Colour, pushed state. |

### text_formated

Class `CViewTextFormated`, takes the attributes of `text`. Uses in `interfaces_v3`: 3.

| Attribute | Type | Default | Meaning |
|---|---|---|---|
| `format` | text |  | Thousands separators. |

### text_id_formated

Class `CViewTextIDFormated`, takes the attributes of `text_id`. Uses in `interfaces_v3`: 6.

| Attribute | Type | Default | Meaning |
|---|---|---|---|
| `format` | text |  | Thousands separators. |

### bitmap_faber_mp

Class `CViewBitmapFaberMp`, takes the attributes of `bitmap`. Uses in `interfaces_v3`: 0.

| Attribute | Type | Default | Meaning |
|---|---|---|---|
| `sheet` | text |  |  |
| `col_noitem` | text |  |  |
| `tx_noitem` | texture |  | Texture of an empty slot. |
| `quantity` | text |  |  |
| `needed_quantity` | text |  |  |

### generic_pointer

Class `CViewPointer`, takes the common attributes. Uses in `interfaces_v3`: 0.

| Attribute | Type | Default | Meaning |
|---|---|---|---|
| `tx_default` | text |  |  |
| `tx_move_window` | text |  |  |
| `tx_resize_BR_TL` | text |  |  |
| `tx_resize_BL_TR` | text |  |  |
| `tx_resize_TB` | text |  |  |
| `tx_resize_LR` | text |  |  |
| `tx_rotate` | text |  |  |
| `tx_scale` | text |  |  |
| `tx_colpick` | text |  |  |
| `tx_pan` | text |  |  |
| `tx_can_pan` | text |  |  |
| `tx_pan_r2` | text |  |  |
| `tx_can_pan_r2` | text |  |  |
| `color` | color | 255 255 255 255 | Colour, normal state. |

### pointer

Class `CViewPointerRyzom`, takes the attributes of `generic_pointer`. Uses in `interfaces_v3`: 4.

### radar

Class `CViewRadar`, takes the common attributes. Uses in `interfaces_v3`: 1.

| Attribute | Type | Default | Meaning |
|---|---|---|---|
| `world_size` | number |  |  |
| `texture_std` | texture |  |  |
| `texture_missionlist` | texture |  |  |
| `texture_missionauto` | texture |  |  |
| `texture_missionstep` | texture |  |  |
| `mini_texture_missionlist` | texture |  |  |
| `mini_texture_missionauto` | texture |  |  |
| `mini_texture_missionstep` | texture |  |  |

Lua properties: `world_size` float.

## Controls

React to the mouse. Node `<ctrl type="...">`. They all take the "Every ctrl and group" attributes.

### Any button (`button`, `text_button`, `tab_button`)

Class `CCtrlBaseButton`, takes the ctrl attributes.

Handlers: see [action-handlers.md](action-handlers.md). `<name>` and its parameters go together: `onclick_l`/`params_l`.

| Attribute | Type | Default | Meaning |
|---|---|---|---|
| `onover` | action handler |  | Mouse enters. |
| `params_over` | handler params |  |  |
| `onclick_l` | action handler |  | Left click. |
| `params_l` | handler params |  |  |
| `ondblclick_l` | action handler |  | Left double click. |
| `params_dblclick_l` | handler params |  |  |
| `onclick_r` | action handler |  | Right click. |
| `params_r` | handler params |  |  |
| `onlongclick_l` | action handler |  | Left button held. |
| `params_longclick_l` | handler params |  |  |
| `onclock_tick` | action handler |  | Run at each interface clock tick. |
| `params_clock_tick` | handler params |  |  |
| `button_type` | text | toggle_button | `push_button`, `toggle_button` or `radio_button` (one pushed among the radio buttons of the same group). |
| `pushed` | bool | false | Initial state. |
| `over_when_pushed` | bool | true | Over texture shown when pushed. |
| `click_when_pushed` | bool | false | A pushed radio button still reacts to a click. |
| `color` | color | 255 255 255 255 | Colour, normal state. |
| `col_pushed` | color | 255 255 255 255 | Colour, pushed state. |
| `col_over` | color | 255 255 255 255 | Colour, mouse over. |
| `global_color_normal` | bool | true |  |
| `global_color_pushed` | bool | true |  |
| `global_color_over` | bool | true |  |
| `menu_l` | text |  | Id of the menu opened by a left click. |
| `menu_r` | text |  | Id of the menu opened by a right click. |
| `menu_b` | text |  | Id of the menu opened by either button. |
| `frozen` | bool | false | Disabled. |
| `frozen_half_tone` | bool | true | Dimmed when frozen. |

Lua properties: `pushed` bool, `col_normal` string, `col_over` string, `col_pushed` string, `col_normal_rgba` rgba, `col_over_rgba` rgba, `col_pushed_rgba` rgba, `frozen` bool, `frozen_half_tone` bool, `onclick_l` string, `params_l` string, `onclick_r` string, `params_r` string, `onover` string, `params_over` string.

Lua methods: `runLeftClickAction()`, `runRightClickAction()`.

### button

Class `CCtrlButton`, takes the attributes of any button (`button`, `text_button`, `tab_button`). Uses in `interfaces_v3`: 390.

| Attribute | Type | Default | Meaning |
|---|---|---|---|
| `tx_normal` | texture |  | Texture, normal state. |
| `tx_pushed` | texture |  | Texture, pushed state. |
| `tx_over` | texture |  | Texture drawn over it when the mouse is on it. |
| `scale` | bool | false | Texture stretched to `w` x `h`. Without it the element takes the size of the texture. |
| `align` | text |  |  |

Lua properties: `texture` string, `texture_pushed` string, `texture_over` string, `scale` bool.

### text_button

Class `CCtrlTextButton`, takes the attributes of any button (`button`, `text_button`, `tab_button`). Uses in `interfaces_v3`: 325.

Its width follows the text (`wmargin`, `wmin`). Styles `text_button_16`, `button_ok`, `button_cancel`.

Takes the text options of [`text`](#text) too (`fontsize`, `shadow`, `color`, `case_mode`, ...).

| Attribute | Type | Default | Meaning |
|---|---|---|---|
| `tx_normal` | texture |  | Base name: `<name>_l.tga`, `<name>_m.tga`, `<name>_r.tga` are loaded. |
| `tx_pushed` | texture |  | Base name, same rule. |
| `tx_over` | texture |  | Base name, same rule. |
| `textid` | text |  | Id of a server string. |
| `hardtext` | text |  | Text; translated when it starts with `ui`. |
| `wmargin` | number | 0 | Added to the width of the text. |
| `wmin` | number | 0 | Minimum width. |
| `hmin` | number | 0 | Minimum height. |
| `text_y` | number | 0 |  |
| `text_x` | number | 0 |  |
| `text_underlined` | bool |  |  |
| `text_posref` | hotspot | MM |  |
| `text_color_normal` | color | 255 255 255 255 |  |
| `text_color_pushed` | color | 255 255 255 255 |  |
| `text_color_over` | color | 255 255 255 255 |  |
| `text_shadow_color_normal` | color | 0 0 0 255 |  |
| `text_shadow_color_pushed` | color | 0 0 0 255 |  |
| `text_shadow_color_over` | color | 0 0 0 255 |  |
| `text_global_color_normal` | bool | true |  |
| `text_global_color_pushed` | bool | true |  |
| `text_global_color_over` | bool | true |  |
| `force_text_over` | bool | false |  |
| `text_header_color` | bool | false |  |

Lua properties: `localize` bool, `hardtext` string, `text` string, `text_x` int, `wmargin` int, `wmin` int, `hmin` int, `texture` string, `texture_pushed` string, `texture_over` string.

Lua methods: `getViewText()`.

### tab_button

Class `CCtrlTabButton`, takes the attributes of `text_button`. Uses in `interfaces_v3`: 75.

Its left click is always `tab_select`; its own `onclick_l` runs after the change of tab. Must have `button_type="radio_button"` (styles `tab_button_new`, `tab_button_16`).

| Attribute | Type | Default | Meaning |
|---|---|---|---|
| `group` | text |  | Group shown by the tab: its id relative to the tab group, else to each of its parents (`content:tab_info`). |

### scroll

Class `CCtrlScroll`, takes the ctrl attributes. Uses in `interfaces_v3`: 196.

| Attribute | Type | Default | Meaning |
|---|---|---|---|
| `tx_bottomleft` | texture | w_scroll_l0_b.tga |  |
| `tx_middle` | texture | w_scroll_l0_m.tga |  |
| `tx_topright` | texture | w_scroll_l0_t.tga |  |
| `scale` | bool | false | Use `w`/`h` instead of the texture size. |
| `vertical` | bool | true |  |
| `align` | one of: T, B, L, R | B |  |
| `min` | number | 0 |  |
| `max` | number | 100 |  |
| `value` | database path |  | Number or database path, when there is no target. |
| `tracksize` | number | 8 | Size of the cursor. |
| `onscroll` | text |  | Handler run while scrolling (name lower-cased). |
| `params` | text |  | Of `onscroll`. |
| `onscrollend` | text |  |  |
| `end_params` | text |  | Of `onscrollend`. |
| `onscrollcancel` | text |  |  |
| `cancel_params` | text |  | Of `onscrollcancel`. |
| `target` | text |  | Group scrolled: full id, or relative to the scroll bar id. It must exist **before** the bar. Its visible size is its `max_h` (or `max_w`); for a `list`, its `w`/`h`/`sizeref`. |
| `target_stepx` | number | 1 |  |
| `target_stepy` | number | 1 |  |
| `step_value` | number | 0 | Value rounded to this step. |
| `cancelable` | bool | false | A right click cancels. |
| `keyboard` | bool | false |  |
| `frozen` | bool | false | Disabled. |

Lua properties: `value` int, `trackPos` int, `trackSize` int, `name` string, `max` int.

Lua methods: `setTarget(string)`, `ensureVisible(element, string, string)`.

### sheet

Class `CDBCtrlSheet`, takes the ctrl attributes. Uses in `interfaces_v3`: 113.

An item, skill, action... slot. Lists of slots: `list_sheet*`.

| Attribute | Type | Default | Meaning |
|---|---|---|---|
| `onclick_l` | action handler |  | Left click. |
| `params_l` | handler params |  |  |
| `onclick_r` | action handler |  | Right click. |
| `params_r` | handler params |  |  |
| `oncandrop` | action handler |  | Condition: must set the answer of the drop. |
| `params_candrop` | handler params |  |  |
| `ondrop` | action handler |  |  |
| `params_drop` | handler params |  |  |
| `oncannotdrop` | action handler |  |  |
| `params_cannotdrop` | handler params |  |  |
| `oncandrag` | action handler |  |  |
| `params_candrag` | handler params |  |  |
| `ondrag` | action handler |  |  |
| `params_drag` | handler params |  |  |
| `nature` | text | item | `item`, `pact`, `skill`, `auto`, `macro`, `guild_flag`, `mission`, `sbrick`, `sphraseid`, `sphrase`, `elevator_destination`, `outpost_building`. |
| `tx_noitem` | texture |  | Texture of an empty slot. |
| `col_noitem` | bool | true |  |
| `use_slot_type_db_entry` | bool | false |  |
| `selection_group` | text | none | Name of a `<sheet_selection>`. |
| `use_quantity` | bool | true | Quantity shown. |
| `read_quantity_from_sheet` | bool | false |  |
| `use_quality` | bool | true | Quality shown. |
| `duplicate_on_drag` | bool | false |  |
| `menu_l` | text |  | Id of the menu opened by a left click. |
| `menu_r` | text |  | Id of the menu opened by a right click. |
| `menu_r_empty_slot` | text |  | Menu of an empty slot. |
| `menu_b` | text |  | Id of the menu opened by either button. |
| `brick_type` | text |  |  |
| `item_slot` | text |  | Accepted equipment slot. |
| `auto_grayed` | bool | false | Grayed when it cannot be used. |
| `brick_over` | bool | false |  |
| `drag_copy` | bool | false |  |
| `force_item_background_generic` | bool | false |  |
| `dragable` | bool |  |  |
| `value` | text |  | Database **branch** of the slot (holds `SHEET`, `QUALITY`, `QUANTITY`...). Required, except for `macro`. |
| `is_shortcut` | bool | false |  |
| `other_hand_slot` | text |  |  |
| `grayed` | bool | false |  |
| `slot` | bool | true |  |
| `hp_buff_icon` | text | ico_heal.tga |  |
| `sap_buff_icon` | text | ico_sap.tga |  |
| `sta_buff_icon` | text | ico_stamina.tga |  |
| `focus_buff_icon` | text | ico_focus.tga |  |
| `regen_text` | bool | true |  |
| `regen_text_y` | number | 2 |  |
| `regen_text_fontsize` | number | 8 |  |
| `regen_text_color` | color |  |  |
| `regen_text_fct` | text |  |  |
| `regen_text_shadow` | bool | true |  |
| `regen_text_outline` | bool | false |  |
| `regen_text_shadow_color` | color |  |  |
| `regen_text_outline_color` | color |  |  |

Lua properties: `sheet` string, `color` rgba, `color1` rgba, `color2` rgba, `back` int, `symbol` int, `invert_symbol` bool, `can_drop` bool, `left_click` string, `right_click` string, `left_click_params` string, `right_click_params` string, `on_drop` string, `on_drop_params` string, `on_can_drop` string, `on_can_drop_params` string.

Lua methods: `getDraggedSheet(...)`, `getItemInfo(...)`, `getName(...)`, `getCreatorName(...)`, `waitInfo(...)`, `buildCrystallizedSpellListBrick(...)`.

From its base `CCtrlDraggable`:

Lua properties: `dragable` bool.

### colpick

Class `CCtrlColPick`, takes the ctrl attributes. Uses in `interfaces_v3`: 2.

| Attribute | Type | Default | Meaning |
|---|---|---|---|
| `texture` | texture |  |  |
| `onchange` | text |  | Text changed. |
| `onchange_params` | text |  |  |
| `dbcolr` | database path |  | Database path of the red written on click. |
| `dbcolg` | database path |  | Green. |
| `dbcolb` | database path |  | Blue. |
| `dbcola` | database path |  | Alpha. |

Lua properties: `r` int, `g` int, `b` int, `a` int, `color` string, `color_over` string.

### tooltip

Class `CCtrlToolTip`, takes the ctrl attributes. Uses in `interfaces_v3`: 62.

### button_link

Class `CCtrlLink`, takes the attributes of `button`. Uses in `interfaces_v3`: 16.

## Groups

Hold other elements. Node `<group type="...">`; without `type` it is an `interface_group`. To place the children, prefer `vbox`, `hbox` and `grid`: [boxes.md](boxes.md). They all take the "Every ctrl and group" and "Every group" attributes. An unknown `type` silently gives an `interface_group`.

### interface_group

Class `CInterfaceGroup`, takes the ctrl attributes. Uses in `interfaces_v3`: 1634.

| Attribute | Type | Default | Meaning |
|---|---|---|---|
| `on_active` | action handler |  | Run when the group is shown. |
| `on_active_params` | handler params |  |  |
| `on_deactive` | action handler |  | Run when the group is hidden. |
| `on_deactive_params` | handler params |  |  |
| `group_onclick_r` | action handler |  | Right click in the group. |
| `group_params_r` | handler params |  |  |
| `group_onclick_l` | action handler |  | Left click in the group. |
| `group_params_l` | handler params |  |  |
| `on_enter` | action handler |  | Enter key (windows and modals). |
| `on_enter_params` | handler params |  |  |
| `on_escape` | action handler |  | Escape key, before the window is hidden. |
| `on_escape_params` | handler params |  |  |
| `overlappable` | bool | true | The window can be placed over others. |
| `escapable` | bool | false | Escape hides the window. |
| `child_resize_w` | bool | false | Width computed from the children. |
| `child_resize_h` | bool | false | Height computed from the children. |
| `child_resize_wmargin` | number | 0 | Added to the computed width. |
| `child_resize_hmargin` | number | 0 | Added to the computed height. |
| `max_w` | number | no limit | Displayed width when the content is larger (scrolling). |
| `max_h` | number | no limit | Displayed height when the content is taller (scrolling). |
| `max_sizeref` | text |  | `sizeref` for `max_w`/`max_h`. |
| `max_sizeparent` | text |  | Reference of `max_sizeref`. |
| `win_priority` | number | normal | 0 (world space) to 5 (highest); use `%win_priority_*`. |
| `use_cursor` | bool | true | The mouse pointer is shown over the group. |
| `lua_class` | text |  | Lua class associated with the group. |

Lua properties: `left_click` string, `right_click` string, `left_click_params` string, `right_click_params` string, `on_active` string, `on_active_params` string, `on_deactive` string, `on_deactive_params` string, `on_enter` string, `on_enter_params` string, `on_escape` string, `on_escape_params` string, `ofsx` int, `ofsy` int, `child_resize_w` bool, `child_resize_wmargin` int, `child_resize_h` bool, `child_resize_hmargin` int, `max_sizeref` string, `max_w` int, `max_h` int, `max_w_real` int (read only), `max_h_real` int (read only).

Lua methods: `find(string)`, `deleteLUAEnvTable(boolean)`, `getEnclosingContainer()`, `addGroup(element)`, `delGroup(element)`, `getNumGroups()`, `getGroup(number)`, `dumpSize()`, `dumpEltsOrder()`, `dumpGroups()`.

### vbox, hbox, grid

Classes `CGroupVBox`, `CGroupHBox`, `CGroupGrid`, take the group attributes. They place their children: one below the other, side by side, in columns. All their attributes are in [boxes.md](boxes.md). They have no Lua property of their own.

### container

Class `CGroupContainer`, takes the group attributes. Uses in `interfaces_v3`: 160.

A window. Children, all with a position in the top row (`TL TL`, `TM TM` or `TR TR`, forced otherwise):

- `<group id="content">`: the body, required in practice;
- `<group id="header_opened">` and `<group id="header_closed">`: strips under the title, unfolded and folded.

The width of the three is given by the window (window minus frame). `content` takes the height of the window when it is resizable, else it needs `h` or `child_resize_h`. A container under the root is a window only when it is in a `<tree>`. The hotspots of its `posref` are ignored: `x` is its left edge, `y` the height of its top edge above the bottom of the screen; it is kept inside the screen.

| Attribute | Type | Default | Meaning |
|---|---|---|---|
| `on_open` | action handler |  | Unfolded. |
| `on_open_params` | handler params |  |  |
| `on_close` | action handler |  | Folded. |
| `on_close_params` | handler params |  |  |
| `on_close_button` | action handler |  | Click on the close button, run just before the window is hidden. |
| `on_close_button_params` | handler params |  |  |
| `on_move` | action handler |  |  |
| `on_move_params` | handler params |  |  |
| `on_deactive_check` | action handler |  | Run before the close button hides the window; can refuse. |
| `on_deactive_check_params` | handler params |  |  |
| `on_resize` | action handler |  |  |
| `on_resize_params` | handler params |  |  |
| `on_alpha_settings_changed` | action handler |  |  |
| `on_alpha_settings_changed_params` | handler params |  |  |
| `on_begin_move` | action handler |  |  |
| `on_begin_move_params` | handler params |  |  |
| `localize` | bool | true | Translate a text that starts with `ui`. |
| `title_class` | text | text | `text`, `formated`, `text_id` or `text_dyn_string`; with the last two the title is a database path. |
| `content_y_offset` | number | 0 |  |
| `title` | text |  | Title, translated when `localize` is true and it starts with `ui`. |
| `title_opened` | text |  | Title when opened. |
| `title_closed` | text |  | Title when closed. |
| `header_active` | bool | true | Title bar shown. |
| `header_color` | database path |  | Database path of the header colour, `UI:SAVE:WIN:COLORS:<name>`. |
| `right_button` | bool | true | Close button shown. |
| `help_button` | bool | as `right_button` | Help button shown. |
| `movable` | bool | false |  |
| `popable` | bool | false |  |
| `lockable` | bool | true |  |
| `locked` | bool | false |  |
| `openable` | bool | true | The title bar folds and unfolds the window. |
| `opened` | bool | false | Unfolded at start. **`false` by default: with `openable="false"` write `opened="true"`.** |
| `modal` | bool | false |  |
| `open_when_popup` | bool | false |  |
| `resizer` | bool | true | Resizable. The height is then `h`, clamped by `pop_min_h`/`pop_max_h`; else it follows the content. |
| `resizer_top_size` | number | -1 |  |
| `max_w` | number | 320 | Limits of the width when the window is not at the front level (inside another container). |
| `min_w` | number | 222 |  |
| `pop_max_w` | number | 500 |  |
| `pop_min_w` | number | 222 | Limits of a resizable window. |
| `pop_max_h` | number | 500 |  |
| `pop_min_h` | number | 48 |  |
| `movable_in_parent_list` | bool | false |  |
| `savable` | bool | true | Position and size saved with the interface configuration. |
| `active_savable` | bool | true | Shown state saved too. |
| `modal_parent` | text |  |  |
| `options` | text |  | Name of the `<options type="layer">` of the frame. |
| `title_delta_max_w` | number | 0 |  |
| `title_over_extend_view_text` | bool | false |  |
| `help_page` | text |  | Page opened by the help button. |

Lua properties: `title` string, `title_opened` string, `title_closed` string, `title_color` string, `pop_min_h` int, `pop_max_h` int, `pop_min_w` int, `pop_max_w` int, `title_delta_max_w` int, `content_y_offset` int, `openable` bool, `opened` bool, `lockable` bool, `locked` bool, `localize` bool, `header_active` bool, `right_button_enabled` bool.

Lua methods: `blink(number)`, `setHeaderColor(string)`, `setModalParentList(string)`.

From its base `CGroupContainerBase`:

Lua properties: `container_alpha` int, `content_alpha` int, `rollover_content_alpha` int, `rollover_container_alpha` int, `use_global_alpha_settings` bool, `on_alpha_settings_changed` string, `on_alpha_settings_changed_params` string.

### modal

Class `CGroupModal`, takes the attributes of `frame`. Uses in `interfaces_v3`: 88.

Shown with `enter_modal`/`push_modal` (`group=<id>`) or `enableModalWindow` in Lua, closed with `leave_modal`. No `<tree>` needed. Hidden at start.

| Attribute | Type | Default | Meaning |
|---|---|---|---|
| `mouse_pos` | bool | true | Placed at the mouse. |
| `exit_click_out` | bool | true | A click outside closes it. |
| `exit_click_l` | bool | false | A left click inside closes it. |
| `exit_click_r` | bool | false |  |
| `exit_click_b` | bool | false |  |
| `force_inside_screen` | bool | false |  |
| `category` | text |  |  |
| `onclick_out` | text |  |  |
| `onclick_out_params` | text |  |  |
| `onpostclick_out` | text |  |  |
| `onpostclick_out_params` | text |  |  |
| `exit_key_pushed` | bool | false | Any key closes it. |

### menu

Class `CGroupMenu`, takes the attributes of `modal`. Uses in `interfaces_v3`: 93.

Children, nested for the sub menus:

- `<action id name handler params cond icon checkable checked formatted selectable grayed usergroup_l usergroup_params_l usergroup_r usergroup_params_r max_visible_line>`: a line; `name` translated when it starts with `ui`; `cond` is an expression, evaluated when the menu opens; `usergroup_l`/`_r` is a template put on the left or right (its params as `name=value|...`);
- `<separator id>`.

Opened with the handler `active_menu` (`menu=<id>`), the `menu_l`/`menu_r` of a button, or `launchContextMenuInGame(id)` in Lua.

| Attribute | Type | Default | Meaning |
|---|---|---|---|
| `extends` | text |  | Id (under `ui:interface`) of a menu whose lines are copied first. |
| `color` | color | 255 255 255 255 | Colour, normal state. |
| `case_mode` | number |  | 0 as is, 1 lower, 2 upper, 3 first letter of the string, 4 of each sentence, 5 of each word; use `%case_*`. |
| `shadow_color` | color | 0 0 0 255 |  |
| `color_over` | color | 255 255 255 255 |  |
| `shadow_color_over` | color | 0 0 0 255 |  |
| `highlight_over` | color |  |  |
| `color_grayed` | color | 128 128 128 255 |  |
| `shadow_color_grayed` | color | 0 0 0 255 |  |
| `space` | number | 3 |  |
| `fontsize` | number | 12 |  |
| `shadow` | bool | false |  |
| `shadow_outline` | bool | false | Outline instead of a shadow. |
| `formatted` | bool | false |  |
| `max_visible_line` | number |  | More lines: scroll. |

Lua methods: `getRootMenu()`, `setMinW(number)`.

### list

Class `CGroupList`, takes the group attributes. Uses in `interfaces_v3`: 93.

Stacks its children in the order of the file, or added in Lua (`addChild`, `addTextChild`). The visible size is given by `w`, `h` and `sizeref`, the real height (vertical list) or width (horizontal list) by the content: the `max_w`, `max_h` and `max_sizeref` of the XML are overwritten. A list too tall scrolls with a `scroll` that targets it.

Takes the text options of [`text`](#text) too (`fontsize`, `shadow`, `color`, `case_mode`, ...).

| Attribute | Type | Default | Meaning |
|---|---|---|---|
| `maxelements` | number | 1024 | Oldest child removed over this number. |
| `addelt` | one of: B, T, L, R | B | Side where children are added: `B` (vertical list, down), `T`, `L`, `R`. |
| `align` | one of: B, T, L, R | L | `L`, `R` (vertical list), `T`, `B` (horizontal). |
| `space` | number | 0 | Pixels between two children. |
| `over` | bool | false | Child under the mouse highlighted. |
| `dynamic_display_size` | bool | false |  |
| `col_over` | color | 255 255 255 32 | Colour, mouse over. |
| `hardtext` | text |  | Text; translated when it starts with `ui`. |
| `textid` | number |  |  |

Lua properties: `childrenNb` int.

Lua methods: `addTextChild(string)`, `addColoredTextChild(string, number, number, number, number)`, `addChild(element)`, `addChildAtIndex(element, number)`, `detachChild(element)`, `clear()`, `delChild(element)`, `upChild(element)`, `downChild(element)`, `getChild(number)`, `getElementIndex(element)`.

### scroll_text

Class `CGroupScrollText`, takes the group attributes. Uses in `interfaces_v3`: 16.

Required children: `<ctrl type="scroll" id="scroll_bar">` and `<group type="list" id="text_list">`. Optional buttons: `button_add`, `button_sub`, `button_newest`, `button_unread`. Without any child, the list is created and the group is as high as its text: the box around it scrolls.

| Attribute | Type | Default | Meaning |
|---|---|---|---|
| `invert_scroll_bar` | bool |  |  |

### edit_box

Class `CGroupEditBox`, takes the group attributes. Uses in `interfaces_v3`: 25.

Optional child `<view type="text" id="edit_text">`: the text, created when absent. In Lua: `input_string`. The template `edit_box_widget` gives the frame and all these options. What the player types is never translated, even when it starts with `ui`.

| Attribute | Type | Default | Meaning |
|---|---|---|---|
| `onenter` | action handler |  | Enter key. |
| `params` | handler params |  | Of `onenter`. |
| `onchange` | text |  | Text changed. |
| `onchange_params` | text |  |  |
| `on_focus_lost` | text |  |  |
| `on_focus_lost_params` | text |  |  |
| `on_focus` | text |  |  |
| `on_focus_params` | text |  |  |
| `max_num_chars` | number |  |  |
| `max_num_bytes` | number |  |  |
| `max_num_return` | number |  |  |
| `max_chars_size` | number |  |  |
| `enter_loose_focus` | bool |  | Enter leaves the edit box. |
| `enter_recover_focus` | bool | true | Enter gives the focus back. |
| `reset_focus_on_hide` | bool |  |  |
| `prompt` | text | > |  |
| `entry_type` | one of: text, integer, positive_integer, float, positive_float, alpha, alpha_num, alpha_num_space, password, filename, playername | text | `text`, `integer`, `positive_integer`, `float`, `positive_float`, `alpha`, `alpha_num`, `alpha_num_space`, `password`, `filename`, `playername`. |
| `menu_r` | text |  | Id of the menu opened by a right click. |
| `max_historic` | number |  | Lines recalled with the arrows. |
| `backup_father_container_pos` | bool |  |  |
| `want_return` | bool |  | Enter adds a line. |
| `clear_on_escape` | bool |  |  |
| `savable` | bool | true | The text is saved with the interface. |
| `max_float_prec` | number |  |  |
| `negative_filter` | text |  | Characters refused. |

Lua properties: `input_string` string, `prompt` string, `cursor_pos` int.

Lua methods: `setupDisplayText()`, `setSelectionAll()`, `setFocusOnText()`, `cancelFocusOnText()`.

From its base `CGroupEditBoxBase`:

Lua properties: `enter_recover_focus` bool.

### combo_box

Class `CDBGroupComboBox`, takes the group attributes. Uses in `interfaces_v3`: 42.

Children: `<view type="text" id="text">` (selected text), `<ctrl type="button" id="select">` (opens the list), both given by the template `combo_box_def1`, and one `<combo_text name="..."/>` per line. In Lua: `selection` (index, -1: none), `addText`, `resetTexts`.

| Attribute | Type | Default | Meaning |
|---|---|---|---|
| `linked_to_db` | bool | true | Selection stored in the database. `false`: no `value` needed. |
| `value` | database path |  | Database path. **Required when `linked_to_db`.** |
| `on_select_start` | text |  | List about to open. |
| `on_change` | text |  | Selection changed. |
| `on_change_params` | text |  |  |

Lua properties: `selection` int, `selectionNb` int, `selection_text` string, `on_change` string, `view_text` string.

Lua methods: `addText(string)`, `setText(number, string)`, `insertText(number, string)`, `setTexture(number, string)`, `getText(number)`, `getNumTexts()`, `removeSelection(arg1)`, `removeText(string)`, `removeTextByIndex(number)`, `resetTexts()`.

### select_number

Class `CDBGroupSelectNumber`, takes the group attributes. Uses in `interfaces_v3`: 9.

Required children: views `slot_number` and `number` (text), ctrls `arrow_up` and `arrow_down` (buttons). The templates `SNH` and `SNV` give them.

| Attribute | Type | Default | Meaning |
|---|---|---|---|
| `value` | database path |  | Database path. **Required.** Set to `min` when the interface is loaded. |
| `loop` | bool | false | From max back to min. |
| `min` | number | 0 |  |
| `max` | number | 0 |  |
| `delta` | number | 1 | Step. |

Lua properties: `min` int, `max` int.

### tab

Class `CGroupTab`, takes the group attributes. Uses in `interfaces_v3`: 18.

Children: `<ctrl type="tab_button">` with the ids `tab0`, `tab1`, `tab2`... **without a gap** (or `tab_array<i>_<j>`): the search stops at the first missing one. The first tab is selected at start.

| Attribute | Type | Default | Meaning |
|---|---|---|---|
| `hide_out_tabs` | bool | false | Hide the tabs that do not fit. |
| `onchange` | text |  | Tabs changed. |
| `onchange_params` | text |  |  |

Lua properties: `tabButtonNb` int, `selection` int, `firstTabButton` int (read only), `lastTabButton` int (read only), `associatedGroupSelection` string.

Lua methods: `addTab(element)`, `addTabWithOrder(element, number)`, `removeTab(number)`, `removeAll()`, `getGroup(number)`, `getTabButton(number)`, `showTabButton(number)`.

### tree

Class `CGroupTree`, takes the group attributes. Uses in `interfaces_v3`: 13.

Children `<node id name handler params cond handler_right params_right color bitmap fontsize y_decal opened show>`, nested.

Lua node functions and properties (`tree:getRootNode()`, `SNode()` creates one):

Lua properties: `Id` string, `Bitmap` string, `FontSize` int, `YDecal` int, `AHName` string, `AHCond` string, `Color` rgba, `AHParams` string, `AHNameRight` string, `AHParamsRight` string, `AHNameClose` string, `AHParamsClose` string, `Opened` bool, `Show` bool, `Text` string.

Lua methods: `getNumChildren()`, `getChild(number)`, `detachChild(arg1)`, `deleteChild(arg1)`, `addChild(arg1)`, `addChildSorted(arg1)`, `addChildSortedByBitmap(arg1)`, `addChildFront(arg1)`, `addChildAtIndex(arg1, number)`, `isChild(arg1)`, `closeAll()`, `getFather()`, `sort()`, `sortByBitmap()`, `getNodeFromId(string)`, `getParentTree()`.

| Attribute | Type | Default | Meaning |
|---|---|---|---|
| `col_over` | color | 255 255 255 128 | Colour, mouse over. |
| `col_select` | color | 255 128 128 128 |  |
| `col_over_back` | color | 64 64 64 255 |  |
| `fontsize` | number | 12 |  |
| `select_ancestor_on_close` | bool | false |  |
| `navigate_one_branch` | bool | false | One branch open at a time. |
| `arbo_open_first` | text | arbo_open_first.tga |  |
| `arbo_close_just_one` | text | arbo_close_just_one.tga |  |
| `arbo_son_without_son` | text | arbo_son_without_son.tga |  |
| `arbo_son_last` | text | arbo_son_last.tga |  |
| `arbo_son` | text | arbo_son.tga |  |
| `arbo_level` | text | arbo_level.tga |  |
| `arbo_x_extend` | text |  |  |
| `rectangle_outline` | bool | false |  |
| `rectangle_x` | number | 0 |  |
| `rectangle_y` | number | 0 |  |
| `rectangle_w` | number | 10 |  |
| `rectangle_h` | number | 10 |  |
| `rectangle_drl` | one of: node | 0 |  |

Lua properties: `navigate_one_branch` bool.

Lua methods: `getRootNode()`, `setRootNode(arg1)`, `forceRebuild()`, `getSelectedNodeId()`, `selectNodeById(string, boolean)`, `selectLine(...)`, `unselect()`, `getNodeUnderMouse()`, `cancelNextSelectLine()`.

### table

Class `CGroupTable`, takes the group attributes. Uses in `interfaces_v3`: 6.

Children `<TR>` holding `<TD>` (capitals). A `TD` is a group (it takes the group attributes) with: `align` (`left`, `center`, `right`), `valign` (`top`, `middle`, `bottom`), `left_margin`, `nowrap`, `bgcolor`, `width` (pixels or `%`), `height`, `colspan`, `rowspan`, `ignore_max_width`, `ignore_min_width`, `add_child_w`.

| Attribute | Type | Default | Meaning |
|---|---|---|---|
| `border` | number |  |  |
| `bordercolor` | color |  |  |
| `cellpadding` | number | 1 |  |
| `cellspacing` | number | 2 |  |
| `bgcolor` | color |  |  |
| `width` | number |  | Pixels or `%`. |
| `continuous_update` | bool | false |  |

### header

Class `CGroupHeader`, takes the attributes of `list`. Uses in `interfaces_v3`: 2.

Row of `header_entry`: the titles of resizable columns.

| Attribute | Type | Default | Meaning |
|---|---|---|---|
| `header_max_size` | number |  |  |

Lua methods: `enlargeColumns(number)`, `resizeColumnsAndContainer(number)`.

### header_entry

Class `CGroupHeaderEntry`, takes the group attributes. Uses in `interfaces_v3`: 1.

| Attribute | Type | Default | Meaning |
|---|---|---|---|
| `wmin` | number | 4 |  |
| `resizer_size` | number | 4 |  |
| `target` | text |  | Id of the column resized. |
| `on_resize` | text |  |  |
| `on_resize_params` | text |  |  |

### frame

Class `CGroupFrame`, takes the group attributes. Uses in `interfaces_v3`: 0.

| Attribute | Type | Default | Meaning |
|---|---|---|---|
| `display` | bool | true | Frame drawn. |
| `color` | color | 255 255 255 255 | Colour, normal state. |
| `options` | texture |  | Name of the `<options type="layer">` of the frame. |

Lua properties: `color` string.

### html

Class `CGroupHTML`, takes the attributes of `scroll_text`. Uses in `interfaces_v3`: 27.

Children: the ones of [`scroll_text`](#scroll_text), or none in a box that scrolls. Runs a web page in the window. The colours and font sizes of the titles (`h1_color`, `text_font_size`...), still written in many XML files, are ignored: the style comes from the CSS (`browser_css_file`).

| Attribute | Type | Default | Meaning |
|---|---|---|---|
| `url` | text |  |  |
| `title_prefix` | text |  |  |
| `error_color` | color | 255 0 0 255 |  |
| `link_color` | color | 0 0 255 255 |  |
| `error_color_global_color` | bool | false |  |
| `link_color_global_color` | bool | false |  |
| `text_color_global_color` | bool | false |  |
| `td_begin_space` | number | 0 |  |
| `paragraph_begin_space` | number | 12 |  |
| `li_begin_space` | number | 4 |  |
| `ul_begin_space` | number | 12 |  |
| `ul_indent` | number | 30 |  |
| `multi_line_space_factor` | number | 0.5 |  |
| `form_text_group` | text | edit_box_widget | Template of a text field. |
| `form_text_area_group` | text | edit_box_widget_multiline |  |
| `form_select_group` | text | html_form_select_widget |  |
| `checkbox_bitmap_normal` | text | checkbox_normal.tga |  |
| `checkbox_bitmap_pushed` | text | checkbox_pushed.tga |  |
| `checkbox_bitmap_over` | text | checkbox_over.tga |  |
| `radiobutton_bitmap_normal` | text | w_radiobutton.png |  |
| `radiobutton_bitmap_pushed` | text | w_radiobutton_pushed.png |  |
| `radiobutton_bitmap_over` | text |  |  |
| `background_bitmap_view` | text | bg | Id of the background view. |
| `home` | text |  | Page of the home button. |
| `browse_next_time` | bool | false |  |
| `browse_tree` | text |  |  |
| `browse_undo` | text |  | Id of the back button. |
| `browse_redo` | text |  | Id of the next button. |
| `browse_refresh` | text |  | Id of the reload button. |
| `timeout` | number |  |  |
| `browser_css_file` | text |  |  |
| `trusted` | bool | true | `false` for the text of a player: no page of this group is ever trusted, whatever its address is and even when Lua gives it with `renderHtml`. No Lua, no `ah:` link, no interface template, no identity of the player in the addresses. There is no Lua property for it. |
| `link_target` | text | this group | Full id of the `html` group that opens the links of the page. |

Lua properties: `url` string, `html` string, `home` string, `timeout` float, `title` string.

Lua methods: `browse(string)`, `refresh()`, `clearUndoRedo()`, `clearRefresh()`, `removeContent()`, `insertText(string, string, boolean)`, `addString(string)`, `addImage(string, boolean)`, `showDiv(string, boolean)`, `parseHtml(string)`, `renderHtml(string)`, `setBackground(string, boolean, boolean)`.

### webig_html

Class `CGroupHTMLWebIG`, takes the attributes of `auth_html`. Uses in `interfaces_v3`: 19.

### list_sheet

Class `CDBGroupListSheet`, takes the group attributes. Uses in `interfaces_v3`: 8.

Takes the sheet options of [`sheet`](#sheet) too: they apply to each cell.

| Attribute | Type | Default | Meaning |
|---|---|---|---|
| `value` | texture |  | Database branch of the list. |
| `wspace` | number | 0 |  |
| `hspace` | number | 0 |  |
| `array` | bool | true | `value` is an array `value0`, `value1`... |
| `lmargin` | number | 0 |  |
| `rmargin` | number | 0 |  |
| `tmargin` | number | 0 |  |
| `bmargin` | number | 0 |  |
| `rowmin` | number | 1 |  |
| `rowmax` | number | no limit |  |
| `maxitem` | number | no limit |  |
| `startitem` | number | 0 |  |
| `column_max` | number | no limit |  |
| `column_factor` | number | 1 |  |
| `column_center` | bool | false |  |
| `display_empty_slot` | bool | false |  |
| `squarify` | bool | false |  |
| `db_animal_status` | text |  |  |
| `dragable` | bool | false |  |

From its base `IListSheetBase`:

Lua properties: `nbelt` int.

### list_sheet_text

Class `CDBGroupListSheetText`, takes the group attributes. Uses in `interfaces_v3`: 1.

Takes the text options of [`text`](#text) too (`fontsize`, `shadow`, `color`, `case_mode`, ...).

Takes the sheet options of [`sheet`](#sheet) too: they apply to each cell.

| Attribute | Type | Default | Meaning |
|---|---|---|---|
| `value` | texture |  | Database branch of the list. |
| `hspace` | number | 0 |  |
| `array` | bool | true | `value` is an array `value0`, `value1`... |
| `maxitem` | number | no limit |  |
| `startitem` | number | 0 |  |
| `xitem` | number | 0 |  |
| `yitem` | number | 0 |  |
| `xtext` | number | 0 |  |
| `ytext` | number | 0 |  |
| `over_color` | color | 255 255 255 0 |  |
| `over_col_pushed` | color | 255 255 255 128 |  |
| `over_col_over` | color | 255 255 255 64 |  |
| `tx_normal` | texture | blank.tga | Texture, normal state. |
| `tx_over` | texture | blank.tga | Texture drawn over it when the mouse is on it. |
| `tx_pushed` | texture | blank.tga | Texture, pushed state. |
| `selection` | bool | true |  |
| `click_when_pushed` | bool | false | A pushed radio button still reacts to a click. |
| `gray_text_with_ctrl` | bool | false |  |
| `db_animal_status` | text |  |  |
| `dragable` | bool | false |  |

From its base `IListSheetBase`:

Lua properties: `nbelt` int.

### auth_html

Class `CGroupHTMLAuth`, takes the attributes of `html`. Uses in `interfaces_v3`: 0.

### build_phrase

Class `CDBGroupBuildPhrase`, takes the group attributes. Uses in `interfaces_v3`: 1.

### career

Class `CGroupCareer`, takes the attributes of `container`. Uses in `interfaces_v3`: 0.

| Attribute | Type | Default | Meaning |
|---|---|---|---|
| `career` | number |  |  |

### compas

Class `CGroupCompas`, takes the attributes of `container`. Uses in `interfaces_v3`: 1.

| Attribute | Type | Default | Meaning |
|---|---|---|---|
| `north_color` | color |  |  |
| `selection_color` | color |  |  |
| `home_color` | color |  |  |
| `respawn_color` | color |  |  |
| `continent_landmark_color` | color |  |  |
| `mission_landmark_color` | color |  |  |
| `user_landmark_color` | color |  |  |
| `new_target_selected_color` | color | 255 127 0 255 |  |

### container_windows

Class `CGroupContainerWindows`, takes the attributes of `container`. Uses in `interfaces_v3`: 1.

### cs_html

Class `CGroupHTMLCS`, takes the attributes of `html`. Uses in `interfaces_v3`: 1.

### edit_box_decor

Class `CGroupEditBoxDecor`, takes the attributes of `edit_box`. Uses in `interfaces_v3`: 0.

| Attribute | Type | Default | Meaning |
|---|---|---|---|
| `tx_tl` | texture |  |  |
| `tx_tm` | texture |  |  |
| `tx_tr` | texture |  |  |
| `tx_bl` | texture |  |  |
| `tx_bm` | texture |  |  |
| `tx_br` | texture |  |  |
| `tx_l` | texture |  |  |
| `tx_r` | texture |  |  |
| `tx_bg` | texture |  |  |

### emoji_text

Class `CGroupEmojiText`, takes the group attributes. A text of several lines, cut at the width that it is given, where `:name:` and the emojis are drawn as the chat of the player draws them: picture 1.2 times as high as the letters, font or text.

It takes the attributes of a view [`text`](#text) that change its look: `hardtext`, `color`, `global_color`, `fontsize`, `fontweight`, `shadow`...

Lua properties: `text` string.

### emoji_grid

Class `CGroupEmojiGrid`, takes the attributes of `list`. Uses in `interfaces_v3`: 1.

### forum_html

Class `CGroupHTMLForum`, takes the attributes of `html`. Uses in `interfaces_v3`: 0.

### group_wheel

Class `CInterfaceGroupWheel`, takes the group attributes. Uses in `interfaces_v3`: 1.

| Attribute | Type | Default | Meaning |
|---|---|---|---|
| `on_wheel_up` | action handler |  |  |
| `on_wheel_up_params` | handler params |  |  |
| `on_wheel_down` | action handler |  |  |
| `on_wheel_down_params` | handler params |  |  |

### html_input_offset

Class `CGroupHTMLInputOffset`, takes the group attributes. Uses in `interfaces_v3`: 3.

| Attribute | Type | Default | Meaning |
|---|---|---|---|
| `y_offset` | number |  |  |

### in_scene

Class `CGroupInScene`, takes the group attributes. Uses in `interfaces_v3`: 1.

| Attribute | Type | Default | Meaning |
|---|---|---|---|
| `in_scene_offset_x` | number | 0 |  |
| `in_scene_offset_y` | number | 0 |  |
| `user_scale` | bool | false |  |

Lua properties: `offset_x` int, `offset_y` int.

### in_scene_bubble

Class `CGroupInSceneBubble`, takes the attributes of `in_scene`. Uses in `interfaces_v3`: 3.

### in_scene_user_info

Class `CGroupInSceneUserInfo`, takes the attributes of `in_scene`. Uses in `interfaces_v3`: 4.

### job

Class `CGroupJob`, takes the attributes of `container`. Uses in `interfaces_v3`: 0.

### list_icon_bag

Class `CDBGroupIconListBag`, takes the attributes of `list_sheet`. Uses in `interfaces_v3`: 1.

| Attribute | Type | Default | Meaning |
|---|---|---|---|
| `inv_type` | text |  | `inv_bag`, ... (`CInventoryManager::invTypeFromString`). |
| `filter_armor` | database path |  |  |
| `filter_weapon` | database path |  |  |
| `filter_tool` | database path |  |  |
| `filter_pet` | database path |  |  |
| `filter_mp` | database path |  |  |
| `filter_missmp` | database path |  |  |
| `filter_tp` | database path |  |  |

### list_sheet_bag

Class `CDBGroupListSheetBag`, takes the attributes of `list_sheet_text`. Uses in `interfaces_v3`: 1.

| Attribute | Type | Default | Meaning |
|---|---|---|---|
| `inv_type` | text |  | `inv_bag`, ... (`CInventoryManager::invTypeFromString`). |
| `filter_armor` | database path |  |  |
| `filter_weapon` | database path |  |  |
| `filter_tool` | database path |  |  |
| `filter_pet` | database path |  |  |
| `filter_mp` | database path |  |  |
| `filter_missmp` | database path |  |  |
| `filter_tp` | database path |  |  |

### list_sheet_bonus_malus

Class `CDBGroupListSheetBonusMalus`, takes the attributes of `list_sheet`. Uses in `interfaces_v3`: 2.

| Attribute | Type | Default | Meaning |
|---|---|---|---|
| `regen_text` | bool | true |  |
| `regen_text_y` | number | -14 |  |
| `regen_text_fontsize` | number | 8 |  |
| `regen_text_color` | color |  |  |
| `regen_text_disabled_color` | color |  |  |
| `regen_text_fct` | text |  |  |

### list_sheet_compo_brick

Class `CDBGroupListSheetTextBrickComposition`, takes the attributes of `list_sheet_text`. Uses in `interfaces_v3`: 1.

| Attribute | Type | Default | Meaning |
|---|---|---|---|
| `xcost` | number | 0 |  |
| `ycost` | number | 0 |  |
| `param_deltax` | number | 0 |  |

### list_sheet_filter_clm_slot

Class `CDBGroupListSheetFilterCLMSlot`, takes the attributes of `list_sheet`. Uses in `interfaces_v3`: 1.

### list_sheet_filter_exchangeable

Class `CDBGroupListSheetFilterExchangeable`, takes the attributes of `list_sheet`. Uses in `interfaces_v3`: 1.

### list_sheet_filter_hotbar_slot

Class `CDBGroupListSheetFilterHotbarSlot`, takes the attributes of `list_sheet`. Uses in `interfaces_v3`: 1.

### list_sheet_guild

Class `CDBGroupListAscensor`, takes the attributes of `list_sheet_text`. Uses in `interfaces_v3`: 1.

### list_sheet_icon_phrase

Class `CDBGroupListSheetIconPhrase`, takes the attributes of `list_sheet`. Uses in `interfaces_v3`: 1.

### list_sheet_mission

Class `CDBGroupListSheetMission`, takes the attributes of `list_sheet_text`. Uses in `interfaces_v3`: 1.

### list_sheet_phraseid

Class `CDBGroupListSheetTextPhraseId`, takes the attributes of `list_sheet_text`. Uses in `interfaces_v3`: 0.

### list_sheet_share

Class `CDBGroupListSheetTextShare`, takes the attributes of `list_sheet_text`. Uses in `interfaces_v3`: 1.

| Attribute | Type | Default | Meaning |
|---|---|---|---|
| `icon_wanted` | text |  |  |
| `icon_not_wanted` | text |  |  |
| `x_wanted` | number | 0 |  |
| `y_wanted` | number | 0 |  |
| `x_nbmember` | number | 0 |  |
| `y_nbmember` | number | 0 |  |
| `x_chance` | number | 0 |  |
| `y_chance` | number | 0 |  |

### list_sheet_text_phrase

Class `CDBGroupListSheetTextPhrase`, takes the attributes of `list_sheet_text`. Uses in `interfaces_v3`: 1.

### list_sheet_trade

Class `CDBGroupListSheetTrade`, takes the attributes of `list_sheet_text`. Uses in `interfaces_v3`: 2.

| Attribute | Type | Default | Meaning |
|---|---|---|---|
| `want_price` | bool | false |  |
| `multiply_price_by_quantity` | bool | false |  |
| `test_drop_or_sell` | bool | false |  |
| `apply_fame_price_factor` | bool | false |  |
| `filter_seller_type` | text |  |  |

### mail_html

Class `CGroupHTMLMail`, takes the attributes of `html`. Uses in `interfaces_v3`: 0.

### map

Class `CGroupMap`, takes the group attributes. Uses in `interfaces_v3`: 3.

The map.

| Attribute | Type | Default | Meaning |
|---|---|---|---|
| `min_h` | number | 50 |  |
| `max_h` | number | 2000 | Displayed height when the content is taller (scrolling). |
| `map_mode` | text |  |  |
| `frustum_view_color` | color | 255 255 255 255 |  |
| `frustum_view_color_over` | color | 255 255 255 127 |  |
| `frustum_view_blend_time_in_ms` | number | 300 |  |
| `player_pos_tex` | text |  |  |
| `compass` | text |  |  |
| `scale_max` | number | 8. |  |
| `scale_max_r2` | number | 8. |  |
| `respawn_selected` | text |  |  |
| `respawn_button` | texture |  |  |
| `frustum_view_texture` | texture |  |  |
| `selection_axis_color` | color |  |  |
| `<family>_landmark_<part>` | see note |  | Families: `user`, `continent`, `mission`, `respawn`, `home_fyros`... Parts: `tex_normal`, `tex_over`, `tex_pushed`, `color_normal`, `color_over`, `color_pushed`, `menu`. |

Lua properties: `continent` string (read only), `texture` string (read only), `map` string.

Lua methods: `isIsland()`, `reload()`, `showPos(...)`.

### menu_compas

Class `CGroupCompasMenu`, takes the attributes of `menu`. Uses in `interfaces_v3`: 1.

| Attribute | Type | Default | Meaning |
|---|---|---|---|
| `compass` | text |  |  |

### modal_get_key

Class `CGroupModalGetKey`, takes the attributes of `modal`. Uses in `interfaces_v3`: 1.

### phrase_skill_filter

Class `CGroupPhraseSkillFilter`, takes the group attributes. Uses in `interfaces_v3`: 0.

| Attribute | Type | Default | Meaning |
|---|---|---|---|
| `node_handler` | text |  |  |

### qcm_html

Class `CGroupHTMLQCM`, takes the attributes of `html`. Uses in `interfaces_v3`: 1.

### quick_help

Class `CGroupQuickHelp`, takes the attributes of `html`. Uses in `interfaces_v3`: 2.

| Attribute | Type | Default | Meaning |
|---|---|---|---|
| `non_selected_color` | color |  |  |
| `non_selected_link_color` | color |  |  |
| `non_selected_global_color` | bool |  |  |
| `non_selected_font_size` | number |  |  |

### skills_displayer

Class `CGroupSkills`, takes the group attributes. Uses in `interfaces_v3`: 1.

| Attribute | Type | Default | Meaning |
|---|---|---|---|
| `template_skill` | text |  |  |
| `node_handler` | text |  |  |

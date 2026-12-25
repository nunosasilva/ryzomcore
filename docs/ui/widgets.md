# Widgets: styles and templates

Ready-made parts of `ryzom/client/data/gamedev/interfaces_v3`. Read [README.md](README.md) first for how `style`, `template` and `instance` work.

The most useful ones:

| Need | Use |
|---|---|
| Button with a text | `<ctrl style="text_button_16" id=".." hardtext=".." onclick_l=".." params_l=".."/>` |
| OK and Cancel | `<instance template="button_ok_cancel" onclick_ok=".." onclick_cancel=".."/>` |
| Close cross | `<ctrl style="button_close" onclick_l=".."/>` |
| Tab | `<group type="tab">` with `<ctrl style="tab_button_new" id="tab0" group="..">` |
| Check box on a database value | `<instance template="check_box" id=".." dblink="UI:.." hardtext=".."/>` |
| Text field | `<instance template="edit_box_widget" id=".." onenter=".."/>`; the edit box is `<id>:eb` |
| Text field with a label | `<instance template="h_label_edit_box" .../>` |
| Combo box | `<group type="combo_box">` holding `<instance template="combo_box_def1"/>`, or `h_label_combo_box` |
| Number with arrows | `SNH` (horizontal), `SNV` (vertical) |
| Scroll bar | `<ctrl style="skin_scroll" id=".." target=".."/>` |
| Frame around an area | `inner_thin_border` (lines), `box_widget`, `frame_widget` |
| Tooltip on a view | `<instance template="text_tt" posparent=".." tooltip=".."/>` |
| Web page window | `webig_browser` |
| Page made of boxes: header, note, lines of values | the styles `header`, `note`, `line_label`...: [boxes.md](boxes.md#styles-of-a-page) |
| Emoji picker for a text field | `<instance template="emoji_button" field=".."/>` |
| Dialog window | `<group style="container_modal">` |

In a cell of the tables, `...` means that the value was cut.

## Styles

The attributes set by each style (the element can override any of them).

### bot_chat_v4.xml

| Style | Type | Attributes |
|---|---|---|
| `xchg_slot` | sheet | `onclick_r="open_help_auto" dragable="true" oncandrop="can_drop_to_exchange" ondrop="proc" params_drop="drop_item" oncannotdrop="put_exchange_item_to_bag" selection_group="inventory_selection" onclick_l="exchange_left_click_on_slot"` |
| `bot_chat_window` | container | `openable="false" opened="true" movable="true" resizer="false" savable="false" header_color="UI:SAVE:WIN:COLORS:BOT" global_color="false" escapable="true" on_close_button="close_bot_chat_program" on_escape="close_bot_chat_program"` |

### config.xml

| Style | Type | Attributes |
|---|---|---|
| `skin_scroll` | scroll | `posref="BL BL" w="8" tx_topright="skin_scroll_t.tga" tx_middle="skin_scroll_m.tga" tx_bottomleft="skin_scroll_b.tga"` |

### encyclopedia.xml

| Style | Type | Attributes |
|---|---|---|
| `ency_title` | text | `color="255 255 255 255" fontsize="14" shadow="true" case_mode="%case_normal"` |
| `ency_title2` | text | `color="255 255 255 192" fontsize="12" shadow="true"` |

### game_config.xml

| Style | Type | Attributes |
|---|---|---|
| `sgc_title` | text | `color="255 255 255 255" fontsize="14" shadow="true" case_mode="%case_normal"` |
| `sgc_title2` | text | `color="255 255 255 192" fontsize="12" shadow="true"` |

### help.xml

| Style | Type | Attributes |
|---|---|---|
| `button_always` | text_button | `id="always" button_type="push_button" tx_normal="w_text_button_normal" tx_pushed="w_text_button_pushed" tx_over="w_text_button_over" global_color_normal="true" global_color_over="true" global_color_pushed="true" text_y="0" fontsize="10" shadow="true" case_mode="%case_upper" wmargin="8"` |

### inventory.xml

| Style | Type | Attributes |
|---|---|---|
| `armor_jewelry_item` | sheet | `menu_r="%self_item_modal_menu" selection_group="inventory_selection" dragable="true" ondrag="inv_drag" params_drag="from_slot" oncandrop="inv_can_drop" oncannotdrop="inv_cannot_drop" ondrop="inv_drop" col_noitem="true" onclick_l="proc" params_l="inv_left_click_on_slot" auto_grayed="false"` |
| `hotbar_item` | sheet | `menu_r="%hotbar_item_modal_menu" selection_group="inventory_selection" dragable="true" ondrag="inv_drag" params_drag="from_slot" oncandrop="can_drop_to_hotbar" oncannotdrop="inv_cannot_drop" ondrop="inv_drop" col_noitem="true" onclick_l="proc" params_l="hotbar_left_click_on_slot" auto_grayed="false"` |
| `defense_armor` | sheet | `menu_r="%self_item_modal_menu" selection_group="inventory_selection" auto_grayed="false"` |

### r2_logic_entities.xml

| Style | Type | Attributes |
|---|---|---|
| `tab_button_logic_entity` | tab_button | `button_type="radio_button" x="0" posref="TR TL" text_x="4" text_posref="ML ML" tx_normal="r2_tab_wide_normal" tx_pushed="r2_tab_wide_pushed" tx_over="r2_tab_wide_over" global_color_normal="true" global_color_over="true" global_color_pushed="true" color="255 255 255 255" col_over="255 255 255 255" col_pushed="255 255 255 255" text_y="-2" fontsize="10" shadow="true" case_mode="%case_upper" wmargin="8" ...` |

### r2_triggers.xml

| Style | Type | Attributes |
|---|---|---|
| `tab_button_sequence` | tab_button | `keep="true" button_type="radio_button" x="0" posref="TR TL" text_x="4" text_posref="ML ML" tx_normal="r2_tab_wide_normal" tx_pushed="r2_tab_sequence_pushed" tx_over="r2_tab_wide_over" global_color_normal="false" global_color_over="false" global_color_pushed="false" color="255 255 255 255" col_over="255 255 255 255" text_y="-2" fontsize="10" shadow="true" wmargin="8" text_color_normal="255 255 255 128" ...` |
| `button_color` | text_button | `button_type="push_button" tx_normal="w_text_button_pushed" tx_pushed="w_text_button_over" tx_over="w_text_button_pushed" global_color_normal="false" global_color_over="false" global_color_pushed="false" text_y="-2" fontsize="10" shadow="true" case_mode="%case_upper" wmargin="8" text_global_color_normal="true" text_global_color_pushed="true" text_global_color_over="true" text_color_normal="255 255 255 128" ...` |

### r2ed.xml

| Style | Type | Attributes |
|---|---|---|
| `valid_txt_button` | text_button | `button_type="push_button" tx_normal="qh_off" tx_pushed="qh_on" tx_over="qh_off" wmin="80" wmargin="40" global_color_normal="false" global_color_over="false" global_color_pushed="false" color="255 255 255 255" col_over="255 255 255 0" col_pushed="255 255 255 255" text_y="-1" fontsize="13" shadow="true" text_color_normal="222 201 182 255" text_color_pushed="222 201 182 255" text_color_over="255 255 255 255" ...` |
| `r2_main_menu_button_style` | text_button | `button_type="push_button" tx_normal="r2_main_menu_normal" tx_pushed="r2_main_menu_pushed" tx_over="r2_main_menu_over" wmargin="8" text_x="28" text_posref="ML ML" global_color="false" force_text_over="true" global_color_normal="false" global_color_over="false" global_color_pushed="false" text_y="-2" fontsize="14" shadow="true" case_mode="%case_upper" text_color_normal="255 255 255 128" text_color_pushed="255 255 255 ...` |
| `tab_button_palette` | tab_button | `button_type="radio_button" x="0" posref="TR TL" text_x="28" text_posref="ML ML" tx_normal="r2_tab_wide_normal" tx_pushed="r2_tab_wide_pushed" tx_over="r2_tab_wide_over" global_color_normal="true" global_color_over="true" global_color_pushed="true" color="255 255 255 255" col_over="255 255 255 255" col_pushed="255 255 255 255" text_y="-2" fontsize="10" shadow="true" case_mode="%case_upper" wmargin="8" ...` |
| `tab_button_npc` | tab_button | `button_type="radio_button" x="0" posref="TR TL" text_x="4" text_posref="ML ML" tx_normal="r2_tab_wide_normal" tx_pushed="r2_tab_wide_pushed" tx_over="r2_tab_wide_over" global_color_normal="true" global_color_over="true" global_color_pushed="true" color="255 255 255 255" col_over="255 255 255 255" col_pushed="255 255 255 255" text_y="-2" fontsize="10" shadow="true" case_mode="%case_upper" wmargin="8" ...` |
| `r2_select_bar_button_style` | text_button | `button_type="push_button" tx_normal="r2_select_bar_start_normal" tx_pushed="r2_select_bar_start_normal" tx_over="r2_select_bar_start_over" wmargin="12" text_x="12" text_posref="ML ML" global_color="false" force_text_over="true" global_color_normal="false" global_color_over="false" global_color_pushed="false" text_y="-2" fontsize="14" shadow="true" text_color_normal="255 255 255 128" text_color_pushed="255 255 255 ...` |
| `r2_select_menu_button_style` | text_button | `button_type="push_button" tx_normal="r2_select_menu" tx_pushed="r2_select_menu_pushed" tx_over="r2_select_menu_over" wmargin="10" text_x="16" text_posref="ML ML" global_color="false" force_text_over="true" global_color_normal="false" global_color_over="false" global_color_pushed="false" text_y="-2" fontsize="14" shadow="true" text_color_normal="255 255 255 128" text_color_pushed="255 255 255 255" ...` |

### r2ed_acts.xml

| Style | Type | Attributes |
|---|---|---|
| `style_ok_act` | text_button | `button_type="push_button" tx_normal="qh_off" tx_pushed="qh_on" tx_over="qh_off" wmin="208" wmargin="8" global_color_normal="false" global_color_over="false" global_color_pushed="false" color="255 255 255 128" col_over="255 255 255 0" col_pushed="255 128 0 192" text_y="-2" fontsize="12" shadow="true" text_color_normal="255 255 255 255" text_color_pushed="255 255 255 255" text_color_over="255 255 255 255" ...` |

### ring_window.xml

| Style | Type | Attributes |
|---|---|---|
| `header_but_style` |  | `global_color_normal="true" global_color_over="true" global_color_pushed="true" color="255 255 255 255" col_over="255 255 255 255" col_pushed="255 255 255 255" text_y="-4" fontsize="10" shadow="true" wmargin="8" text_color_normal="255 255 255 192" text_color_pushed="255 255 255 255" text_color_over="255 255 255 220" text_global_color_normal="true" text_global_color_pushed="false" text_global_color_over="true"` |
| `rap_checkbox` | button | `button_type="toggle_button" posref="BL TL" x="0" y="0" tx_normal="w_slot_on.tga" tx_pushed="w_opacity_on.tga" tx_over="w_slot_on.tga" color="255 255 255 255" col_pushed="255 255 255 255" col_over="255 255 255 0" pushed="true"` |

### ryzhome_toolbar.xml

| Style | Type | Attributes |
|---|---|---|
| `button_over` | button | `id="button_over" button_type="push_button" posref="TR TR" x="0" y="0" h="39" w="44" scale="true" tx_over="W_button_32_over.tga" global_color_normal="false" global_color_pushed="false"` |
| `button_over` |  | `id="over" posref="TL TL" render_layer="-1" y="1" w="600" h="44" scale="true" button_type="push_button" tx_normal="blank.tga" tx_pushed="blank.tga" tx_over="blank.tga" color="255 255 255 0" col_over="255 255 255 64" col_pushed="255 255 255 128" global_color_over="false"` |

### taskbar.xml

| Style | Type | Attributes |
|---|---|---|
| `mk_sub_menu` | modal | `button_type="push_button" w="133" pop_max_h="400" movable="true" resizer="false" global_color="true" openable="false" opened="true" active="false" escapable="true" right_button="false" savable="false" header_color="UI:SAVE:WIN:COLORS:MEM" exit_click_out="true" exit_click_l="true" force_inside_screen="true" posref="TL BR"` |

### widgets.xml

| Style | Type | Attributes |
|---|---|---|
| `dynchat_desc` | text | `fontsize="12" justification="dont_clip_word" color="0 0 0 255" global_color="false" multi_line="true" multi_line_space="0" line_maxw="320" multi_line_maxw_only="true"` |
| `dynchat_option` | text_id | `dynamic_string="true" format_taged="true" fontsize="10" justification="dont_clip_word" color="0 0 64 255" underlined="true" global_color="false" multi_line="true" multi_line_space="0" line_maxw="320" multi_line_maxw_only="true"` |
| `dynchat_option_but` | button_link | `posref="TL TL" x="0" y="0" sizeref="wh" w="0" h="0" onclick_l="dynchat_click_option"` |
| `container_modal` | container | `movable="true" resizer="false" global_color="false" openable="false" opened="true" active="false" escapable="true" right_button="true"` |
| `button_ok` | text_button | `id="ok" button_type="push_button" tx_normal="w_text_button_normal" tx_pushed="w_text_button_pushed" tx_over="w_text_button_over" global_color_normal="true" global_color_over="true" global_color_pushed="true" text_y="0" fontsize="10" shadow="true" case_mode="%case_upper" wmargin="8"` |
| `button_cancel` | text_button | `id="cancel" button_type="push_button" tx_normal="w_text_button_normal" tx_pushed="w_text_button_pushed" tx_over="w_text_button_over" global_color_normal="true" global_color_over="true" global_color_pushed="true" text_y="0" fontsize="10" shadow="true" case_mode="%case_upper" wmargin="8"` |
| `button_close` | button | `id="close" button_type="push_button" posref="TR TR" x="0" y="0" tx_normal="W_close_1.tga" tx_pushed="W_close_1.tga" tx_over="W_button_12_over.tga" global_color_normal="false" global_color_pushed="false"` |
| `text_button_16` | text_button | `button_type="push_button" tx_normal="w_text_button_normal" tx_pushed="w_text_button_pushed" tx_over="w_text_button_over" global_color_normal="true" global_color_over="true" global_color_pushed="true" text_y="0" fontsize="10" shadow="true" case_mode="%case_upper" wmargin="8" text_color_normal="255 255 255 128" text_color_pushed="255 255 255 255" text_color_over="255 255 255 255"` |
| `header` |  | `frame="header" margin="4" space="8" valign="middle"` |
| `header_title` |  | `color="173 216 230 255" global_color="false" fontsize="16" fontweight="bold" shadow="true"` |
| `header_subtitle` |  | `color="255 165 0 255" global_color="false" fontsize="12" shadow="true"` |
| `note` |  | `bgcolor="223 210 176 255" margin="5" space="8" skip_empty="true"` |
| `note_text` |  | `color="0 0 0 255" global_color="false" fontsize="12"` |
| `line_label` |  | `color="173 216 230 255" global_color="false" fontsize="12" shadow="true"` |
| `line_value` |  | `color="255 165 0 255" global_color="false" fontsize="12" shadow="true"` |
| `edit_button` | button | `button_type="push_button" scale="true" w="16" h="16" tx_normal="r2_icon_scenario_small.tga" tx_pushed="r2_icon_scenario_small.tga" tx_over="r2_icon_scenario_small.tga" color="255 255 255 190" col_over="255 255 255 255" col_pushed="255 255 255 255" global_color_normal="false" global_color_over="false" global_color_pushed="false"` |
| `text_button_header` | text_button | `button_type="push_button" tx_normal="w_text_button_normal" tx_pushed="w_text_button_pushed" tx_over="w_text_button_over" text_y="0" fontsize="10" shadow="true" case_mode="%case_upper" wmargin="8" text_color_normal="255 255 255 128" text_color_pushed="255 255 255 255" text_color_over="255 255 255 255" global_color_normal="false" global_color_over="false" global_color_pushed="false" text_global_color_normal="false" ...` |
| `new_element_header` | text_button | `button_type="push_button" tx_normal="w_text_button_normal" tx_pushed="w_text_button_pushed" tx_over="w_text_button_over" global_color_normal="true" global_color_over="true" global_color_pushed="true" text_y="0" fontsize="10" shadow="true" case_mode="%case_upper" wmargin="8" text_global_color_normal="true" text_global_color_pushed="true" text_global_color_over="true" text_color_normal="255 255 255 128" ...` |
| `new_element_content` | text_button | `button_type="push_button" tx_normal="w_text_button_normal" tx_pushed="w_text_button_pushed" tx_over="w_text_button_over" text_y="0" fontsize="10" shadow="true" case_mode="%case_upper" wmargin="8" global_color_normal="true" global_color_over="true" global_color_pushed="true" text_global_color_normal="true" text_global_color_pushed="true" text_global_color_over="true" text_color_normal="255 255 255 128" ...` |
| `qh_button` | text_button | `button_type="radio_button" tx_normal="qh_off" tx_pushed="qh_on" tx_over="qh_off" wmin="208" wmargin="8" global_color_normal="true" global_color_over="true" global_color_pushed="false" color="255 255 255 128" col_over="255 255 255 0" col_pushed="255 128 0 192" text_y="0" fontsize="12" shadow="true" text_color_normal="255 255 255 255" text_color_pushed="255 255 255 255" text_color_over="255 255 255 255" ...` |
| `defense_style_button` | text_button | `button_type="radio_button" tx_normal="qh_off" tx_pushed="qh_on" tx_over="qh_off" wmin="86" wmargin="8" global_color_normal="true" global_color_over="true" global_color_pushed="false" color="255 255 255 128" col_over="255 255 255 0" col_pushed="255 190 0 192" text_y="0" fontsize="12" shadow="true" text_color_normal="255 255 255 160" text_color_pushed="255 255 255 255" text_color_over="255 255 255 255" ...` |
| `defense_button` | button | `button_type="radio_button" tx_normal="W_slot_item_selected.tga" tx_pushed="W_slot_item_selected.tga" tx_over="W_slot_item_selected.tga" color="255 255 255 0" col_over="255 255 255 255" col_pushed="255 190 0 255" global_color_normal="true" global_color_over="true" global_color_pushed="false"` |
| `quit_button` | text_button | `button_type="push_button" tx_normal="Quit_button_normal" tx_pushed="Quit_button_pushed" tx_over="Quit_button_over" wmargin="12" global_color_normal="false" global_color_over="false" global_color_pushed="false" color="255 255 255 255" col_over="255 255 255 255" col_pushed="255 255 255 255" text_y="0" fontsize="14" shadow="true" text_color_pushed="255 255 255 255" text_color_over="255 255 255 255" ...` |
| `tab_button_16` | tab_button | `button_type="radio_button" x="-2" posref="TR TL" tx_normal="w_text_button_normal" tx_pushed="w_text_button_pushed" tx_over="w_text_button_over" global_color_normal="true" global_color_over="true" global_color_pushed="true" text_y="0" fontsize="10" shadow="true" case_mode="%case_upper" wmargin="8" text_color_normal="255 255 255 128" text_color_pushed="255 255 255 255" text_color_over="255 255 255 255"` |
| `tab_button_new` | tab_button | `button_type="radio_button" x="0" posref="TR TL" tx_normal="w_tab_normal" tx_pushed="w_tab_pushed" tx_over="w_tab_over" global_color_normal="true" global_color_over="true" global_color_pushed="true" color="255 255 255 255" col_over="255 255 255 255" col_pushed="255 255 255 255" text_y="0" fontsize="10" shadow="true" case_mode="%case_upper" wmargin="8" text_color_normal="255 255 255 128" text_color_pushed="255 255 255 ...` |
| `container_proposal` | container | `w="260" h="512" pop_max_h="512" resizer="false" active="false" savable="false" openable="false" opened="true" movable="true"` |
| `inv_container` | container | `w="350" h="310" resizer="true" pop_min_w="350" pop_min_h="110" pop_max_w="920" pop_max_h="1600" movable="true" active="false" opened="true" openable="false" global_color="false" global_color_over="true"` |
| `inv_container_guild` | container | `w="336" h="310" resizer="true" pop_min_w="336" pop_min_h="110" pop_max_w="920" pop_max_h="1600" movable="true" active="false" opened="true" openable="false" global_color="false" global_color_over="true"` |

## Templates

Columns: the parameters with their default (an empty default is shown as `name=`), then the parameters that have no default and must be given. **R**: `keep="true"`, usable from Lua at runtime.

### actions.xml

| Template | R | Root | Parameters | Required |
|---|---|---|---|---|
| `openable_window_list` |  | value |  |  |
| `container_window_list` |  | value |  |  |
| `popable_window_list` |  |  |  |  |

### bot_chat_v4.xml

| Template | R | Root | Parameters | Required |
|---|---|---|---|---|
| `thin_bc_border` |  | view:bitmap | `posparent=parent` |  |
| `large_button` |  | view:bitmap | `posparent=parent` |  |
| `flag_sheet` |  | group | `id= posparent=parent posref=TL TL x=0 y=0 w=0 h=34` |  |
| `flag_back` |  | group | `id= posparent=parent posref=TL TL x=0 y=0 w=0 h=34 texture= value=` |  |
| `flag_symbol` |  | group | `id= posparent=parent posref=TL TL x=0 y=0 w=0 h=34 texture= value=` |  |
| `skill_points_copy` |  | link | `id=` |  |
| `argent_fame` |  | group | `posparent=parent x=0 y=0 w=110 h=16 posref=TL TL id= value= value_fame=` |  |
| `argent_diff` |  | group | `posparent=parent x=0 y=0 w=110 h=16 posref=TL TL id= value_high= value_low=` |  |
| `temp_list_sell` |  | group:list_sheet_trade | `id= dbentry= db_animal_status=` |  |
| `temp_list_buy` |  | group:list_sheet_trade | `id= use_quantity= filter_seller_type=none onclick_r=open_help_auto menu_r=` |  |
| `botchat_buy_filter` |  | group | `id= posparent= posref= x= y= w= h= text= dialog_title= dbext= maxvalue=` |  |
| `ctrl_botchat_buy_mp_filter_base` |  | ctrl:button view:bitmap | `id= posparent= posref=TR TL x=2 y=0 ft= ico= tooltip=` |  |
| `ctrl_botchat_buy_mp_filter` |  | instance:ctrl_botchat_buy_mp_filter_base | `id= posparent= posref=TR TL x=2 y=0 ft= ico=` |  |

### compass.xml

| Template | R | Root | Parameters | Required |
|---|---|---|---|---|
| `playlist_song` | R | group | `id= posparent=parent posref=TL TL w=206 h=20 line_maxw=160 index=0` |  |

### config.xml

| Template | R | Root | Parameters | Required |
|---|---|---|---|---|
| `temp_music_for_mission` |  | link | `index=` |  |
| `temp_link_team_bars` |  | link | `index=` |  |
| `temp_link_animal_bars` |  | link | `index=` |  |

### encyclopedia.xml

| Template | R | Root | Parameters | Required |
|---|---|---|---|---|
| `step_icon` |  | group | `id= posref= posparent= w=16 h=16 x=2 y=0 done=` |  |
| `rite_icon` |  | group | `id= posref= posparent=parent w=24 h=24 x=0 y=0 done=` |  |
| `rite` |  | group | `id= posref=TL TL posparent=parent sizeref=w w=0 h=0 x=0 y=0 hardtext=` |  |
| `task` |  | group | `id= posref=TL TL posparent=parent sizeref=w w=0 h=0 x=0 y=0 hardtext=` |  |

### game_config.xml

| Template | R | Root | Parameters | Required |
|---|---|---|---|---|
| `tgcw_color` |  | group | `id=color_chooser posref=TL TL x=0 y=0 posparent=parent` | `text`, `title`, `tooltip` |
| `tgcw_color2` |  | group | `id=color_chooser posref=TL TL x=0 y=0 posparent=parent` | `text`, `title`, `tooltip` |
| `tgcw_scrollbarint` |  | group | `id=color_chooser posref=TL TL x=0 y=0 posparent=parent` | `text` |
| `tgcw_scrollbarfloat` |  | group | `id=color_chooser posref=TL TL x=0 y=0 posparent=parent` | `text` |
| `tgcw_checkbox` |  | group | `id=color_chooser posref=TL TL x=0 y=0 posparent=parent tooltip=` | `text` |
| `tgcw_checkbox2` |  | group | `id=color_chooser posref=TL TL x=0 y=0 posparent=parent` | `text` |
| `tgcw_combo_default` |  | group | `id=combo_default posparent=parent posref=TL TL x=0 y=-18 value=` |  |
| `tgcw_combo_emoji_mode` |  | group | `id=combo_emoji_mode posparent=parent posref=TL TL x=0 y=-18 text= value=` |  |

### guild.xml

| Template | R | Root | Parameters | Required |
|---|---|---|---|---|
| `member_template` | R | group | `posparent=parent posref=TL TL h=16 id=` |  |

### haircut.xml

| Template | R | Root | Parameters | Required |
|---|---|---|---|---|
| `but_slider` | R | group | `posref=TL TL x=0 y=0 w=122 h=32 id= posparent=parent sizeref= value= max=` |  |

### help.xml

| Template | R | Root | Parameters | Required |
|---|---|---|---|---|
| `context_help_tl` | R | group | `id=` |  |
| `context_help_tr` | R | group | `id=` |  |
| `context_help_br` | R | group | `id=` |  |
| `context_help_bl` | R | group | `id=` |  |
| `context_help_html_br` | R | group | `id=` |  |
| `context_help_html_tl` | R | group | `id=` |  |
| `context_help_html_tr` | R | group | `id=` |  |
| `context_help_html_bl` | R | group | `id=` |  |
| `context_help_html_mm` | R | group | `id=` |  |

### hide_n_hype.xml

| Template | R | Root | Parameters | Required |
|---|---|---|---|---|
| `hide_n_hype_timer` | R | group | `w=100 h=50 x=0 y=-5 font_size=30 text_color=0 185 0 255 timer=00:00 id=` |  |
| `hide_n_hype_text` | R | group | `x=0 y=0 font_size=30 text_color=0 185 0 255 hardtext= id= w=60 h=20` |  |
| `hide_n_hype_button_images` | R | group | `render_layer1=1 render_layer2=2 tooltip= w=40 h=40 bg= img1= x=0 y=0 lua_function= ctrl_active=true` | `id` |
| `hide_n_hype_only_images` | R | group | `render_layer1=1 tooltip= w=16 h=16 img1= x=0 y=0` | `id` |
| `hide_n_hype_3d_preview` | R | group | `id= shape=` |  |

### info_player.xml

| Template | R | Root | Parameters | Required |
|---|---|---|---|---|
| `tipc_score` |  | group | `posparent=parent x=0 y=0 h=16 posref=TL TL id= sizeref=w w=0 text= val= maxval= baseval= tooltip=` |  |
| `tipc_scoreEP` |  | group | `posparent=parent x=0 y=0 h=16 posref=TL TL id= sizeref=w w=0 text= val= maxval= baseval= level= mod= tooltip=` |  |
| `tipc_charac` |  | group | `posparent=parent x=0 y=0 h=16 posref=TL TL id= sizeref=w w=0 text= val= suffix= tooltip=` |  |
| `tipc_characReg` |  | group | `posparent=parent x=0 y=0 h=16 posref=TL TL id= sizeref=w w=0 text= val= baseval= suffix= tooltip=` |  |
| `tipc_magic_protect` |  | group | `posparent=parent x=0 y=0 h=16 posref=TL TL id= sizeref=w w=0 val= tooltip=` |  |
| `tipc_magic_resist` |  | group | `posparent=parent x=0 y=0 h=16 posref=TL TL id= sizeref=w w=0 val= tooltip=` |  |
| `ecosystem_points` |  | group | `posparent=parent x=0 y=0 h=16 posref=TL TL id= sizeref=w w=0 text=` |  |
| `level_rrps` |  | group | `posparent=parent x=0 y=0 h=16 posref=TL TL id= sizeref=w w=0 text= val= tooltip=` |  |
| `jauge_rating` |  | group | `posparent=parent x=0 y=0 h=16 posref=TL TL id= w=156 color= color_gray= text= val= maxval=` |  |
| `ring_rating` |  | group | `posparent=parent x=0 y=0 h=20 posref=TL TL id= sizeref=w w=0 text=` |  |
| `fame_bar` | R | group | `x=0 y=0 w=204 h=28 posref=TL TL id= path=` |  |
| `fame_tribe_line` | R | group | `x=0 y=0 w=400 h=28 posref=TL TL id= path=` |  |
| `fame_tribe_line_icon` | R | group | `x=0 y=0 w=400 h=28 posref=TL TL posparent= id= path= hardtext= icon=` |  |
| `t_mission_proc_title_step` |  | action | `nb=` |  |
| `t_mission_proc_title_histo` |  | action | `nb=` |  |
| `t_mission_title` |  | view:bitmap view:text_id ctrl:button link | `id= stepindex= x=0 posref=BL TL posparent=parent tooltip=` |  |
| `t_group_mission_proc_title_step` |  | action | `nb=` |  |
| `t_group_mission_proc_title_histo` |  | action | `nb=` |  |
| `t_group_mission_title` |  | view:bitmap view:text_id ctrl:button link | `id= stepindex= x=0 posref=BL TL posparent=parent tooltip=` |  |
| `t_mission_step` |  | view:text_id | `id= stepindex= x=0 posref=BL TL posparent=parent` |  |
| `t_mission_histo` |  | view:text_id | `id= stepindex= x=0 posref=BL TL posparent=parent` |  |
| `t_mission_title_changed_observer` |  | link |  | `attr`, `db_path`, `handler`, `index` |
| `message_popup` | R | group | `posparent=parent posref=BM BM h=16 id=` |  |
| `message_popup_center` | R | group | `posparent=parent posref=BM BM id=` |  |
| `skill_popup` | R | group | `posparent=parent posref=BM BM h=16 id= skillid=` |  |
| `rpjob_title` |  | group | `h=48 id= posparent=parent posref=TL TL sizeref=w suffix= text= tooltip= val= w=0 x=0 y=0` | `color`, `margin_x`, `rpjob_icon` |
| `rpjob_infos` |  | group | `h=48 id= posparent=parent posref=TL TL sizeref=w suffix= text= tooltip= val= w=0 x=0 y=0` | `margin_x`, `rpjob_icon` |
| `ark_mission` | R | group | `w=45 h=45 ctrl_h=44 icon=blank.tga tooltip= text1= text2= text3= text1_color=255 255 255 255 text2_color=255 255 255 255 text3_color=255 255 255 255 color=0 0 0 0 color_over=255 255 255 50 shadow=true bg=w_slot_item.tga params_l= params_r= tx_over=blank.tga icon_x=0 icon_y=0 text_x=4 text_y=0 font_size=10` | `id` |

### interaction.xml

| Template | R | Root | Parameters | Required |
|---|---|---|---|---|
| `jauges_target` |  | view:bar3 ctrl:tooltip | `x=0 y=0 posref=TR TR` |  |
| `jauge_score_target` |  | group | `posparent=parent x=0 y=0 h=16 posref=TL TL id= w=156 color= text= val= maxval=` |  |
| `people_list_container` | R | group:container | `active=true movable=false openable=false opened=true id=system` |  |
| `people_list_container_with_add_edit_box` | R | group:container | `active=true movable=false opened=true id=system` |  |
| `chat_emoji_button` | R | ctrl:button | `id=but_emoji posparent=parent posref=BR BL x=2 y=1` |  |
| `chat_id` | R | group:container | `posparent=parent w=256 h=64 title=` | `id` |
| `clearable_chat_id` | R | group:container | `posparent=parent w=256 h=64 title=` | `id` |
| `chat_no_eb_id` | R | group:container | `posparent=parent w=256 h=64 title=` | `id` |
| `filtered_chat_id` | R | group:container | `posparent=parent w=256 h=64 title=` | `id` |
| `temp_tab_dyn_chat` | R | ctrl:tab_button_new link | `nb= id= posparent= posref=TR TL` |  |
| `main_chat_group` | R | group:container | `posparent=parent w=256 h=64 title=` | `id` |
| `system_info_id` | R | group:container | `w=256 h=16 title= title_opened=uiInfosSystem` | `id` |
| `mate_id` | R | group:container | `posparent=parent w=256 h=64 title= leader=0 team_mate_index=` | `id` |
| `contact_id_ignore` | R | group:container | `posparent=parent w=160 h=64 title=` | `id` |
| `contact_id_friend` | R | group:container | `posparent=parent w=256 h=64 title=` | `id` |
| `people_list_group_header` | R | group:container | `active=true movable=false opened=true id=system` |  |
| `contact_chat_friend` | R | group:container | `posparent=parent w=256 h=64 title=` | `id` |
| `chat_menu_button` | R | group | `id=but chat_db=AROUND_ME` |  |
| `around_me_id` | R | group:container | `posparent=parent w=256 h=64 title=` | `id` |
| `dynamic_chat_id` | R | group:container | `posparent=parent w=256 h=64 title= dyn_chat_nb=` | `id` |
| `chat_quote_preview` | R | group | `edit_box=` | `id` |
| `arkshop_inv_item` | R | group | `sheetdb=UI:TEMP:ARK:ITEM:0 usesheet=false isvirtual=true lock=false render_layer1=1 render_layer2=2 fontsize=11 fontsize2=11 fontsize3=11 render_layer3=3 render_layer4=4 w=45 over=grey_0.tga img1scale=false img2scale=false img1=token_basic.tga img2= img3= tooltip= quality= quantity= overlay= text= text2= text3= overlay_active=0 overlay2_active=0 qualquan_active=0 color=255 255 255 255 gc1=false gc2=false gc3=false ctrlcolor=0 0 0 0 color2=255 255 255 255 color3=255 255 255 255 colover=255 255 255 30 bg=w_slot_item.tga params_l= params_r= x=0 y=0` | `id` |
| `arkshop_inv_mission` | R | group | `sheetdb=UI:TEMP:ARK:ITEM:0 usesheet=false usesheet_reward=false isvirtual=true render_layer1=1 render_layer2=2 fontsize=10 render_layer3=3 w=45 img1=token_basic.tga img2= img3= tooltip= quality= quantity= overlay= text= text2= text3= color=255 255 255 255 gc1=false gc2=false gc3=false ctrlcolor=0 0 0 0 color2=255 255 255 255 color3=255 255 255 255 colover=255 255 255 30 bg=w_slot_item.tga params_l= params_r= x=0 y=0` | `id` |

### inventory.xml

| Template | R | Root | Parameters | Required |
|---|---|---|---|---|
| `img_button` | R | group | `id=image_button ok_text=uittOK tx_over=blank.tga cancel_text=uittCancel posparent=parent posref=BM TM onclick_ok= onclick_ok_param= x=0 y=0 tooltip_ok= avoid_resize_parent=false` |  |
| `image_button` |  | group | `tx_over=blank.tga onclick_l= params_l=` | `id` |
| `itemgroups_item` | R | group | `posparent=parent posref=TL TL h=24 id=` | `name` |
| `tinv_equip` |  | group |  |  |
| `tinv_hotbar` |  | group | `x=0 y=0` |  |
| `tinv_animal` |  | group | `id= bag_entry= info_entry= icon_db=` |  |
| `ctrl_memory` |  | ctrl:sheet link | `index= posref=TL TL posparent=parent x=0 y=0 tx_noitem=` |  |
| `ctrl_alt_memory` |  | ctrl:sheet link | `index= posref=TL TL posparent=parent x=0 y=0 tx_noitem=` |  |
| `lock_button` |  | ctrl:button | `id= posparent=parent posref=TL TL x=0 y=0 w=24 h=9 active=true` |  |
| `t_team_share_member` |  | view:text_id view:bitmap link | `id= memberid= x=0 y=0 y1=0 posref=TL TL posparent=parent` |  |
| `defense_value` | R | group | `x=0 y=1 w=40 h=12 posref=BM BM id= val_defense= parent=` | `posparent` |

### login_main.xml

| Template | R | Root | Parameters | Required |
|---|---|---|---|---|
| `t_shard` | R | group | `id= posref=TL TL posparent=parent` |  |
| `t_cat` | R | group | `id= posref=TL TL posparent=parent` |  |
| `log_box_blank` | R | group | `posref=TL TL x=0 y=0 w=64 h=16 id= posparent=parent sizeref= color=200 255 230 50` |  |

### login_widgets.xml

| Template | R | Root | Parameters | Required |
|---|---|---|---|---|
| `bk_scroll` | R | group | `posref=TR TR x=0 y=0 w=24 h=24 id= posparent=parent sizeref=` |  |
| `log_box` | R | group | `posref=TL TL x=0 y=0 w=64 h=16 id= posparent=parent sizeref=` |  |
| `server_box` | R | group | `posref=TL TL x=0 y=0 w=64 h=16 id= posparent=parent sizeref=` |  |
| `log_box_frame` | R | group | `posref=TL TL x=0 y=0 w=64 h=16 id= posparent=parent sizeref=` |  |
| `edit_box_log` | R | group | `posref=TL TL text_x=0 text_y=0 text_ref=BL BL multi_line=false x=0 y=0 w=0 h=0 id=eb posparent=parent onenter=chat_box_entry params= reset_focus_on_hide=true on_focus= on_focus_params= enter_loose_focus=true prompt=> enter_recover_focus=true max_num_chars=256 menu_r= onchange= onchange_params= entry_type=text max_historic=0 fontsize=10 shadow=true shadow_x=1 shadow_y=1 shadow_color=0 0 0 255 shadow_outline=false backup_father_container_pos=false want_return=false color=255 255 255 255` |  |
| `edit_box_widget_multiline` | R | group | `posref=TL TL text_x=0 text_y=0 text_ref=BL BL child_resize_h=true multi_line=true x=0 y=0 w=0 h=0 sizeref= id=eb posparent=parent onenter=chat_box_entry params= reset_focus_on_hide=true enter_loose_focus=true prompt=> enter_recover_focus=true max_num_chars=10000 menu_r= onchange= onchange_params= entry_type=text max_historic=40 fontsize=10 fontweight= fontstyle= shadow=true shadow_x=1 shadow_y=1 shadow_color=0 0 0 255 shadow_outline=false backup_father_container_pos=false want_return=false color=255 255 255 255 sizeref_eb=w render_layer=0 multi_min_line=0` |  |
| `edit_box_widget_multiline_2` | R | group | `posref=TL TL text_x=0 text_y=0 text_ref=BL BL child_resize_h=true multi_line=true x=0 y=0 w=0 h=0 sizeref= id=eb posparent=parent onenter=chat_box_entry params= reset_focus_on_hide=true enter_loose_focus=true prompt=> enter_recover_focus=true max_num_chars=10000 menu_r= onchange= onchange_params= entry_type=text max_historic=40 fontsize=10 shadow=true shadow_x=1 shadow_y=1 shadow_color=0 0 0 255 shadow_outline=false backup_father_container_pos=false want_return=false color=255 255 255 255 sizeref_eb=w render_layer=0` |  |
| `menu_separator` | R | group |  |  |
| `menu_separator_empty` | R | group |  |  |
| `menu_checkbox` | R | group | `onclick_l= params_l=` |  |
| `SNH` |  | group:select_number | `id= value= loop=true min=0 max=9 posparent=parent posref=MM MM x=0 y=0 w=28 h=20 delta=1` |  |
| `SNV` |  | group:select_number | `id= value= loop=true min=0 max=9 posparent=parent posref=MM MM x=0 y=0 w=16 h=40 delta=1` |  |
| `inner_thin_border_group` | R | group | `posparent=parent inherit_gc_alpha=false posref=BL BL w=0 h=0` |  |
| `edit_box_widget` | R | group | `posref=TL TL text_x=0 text_y=0 text_ref=BL BL child_resize_h=true multi_line=false x=0 y=0 w=0 h=0 sizeref= id=eb posparent=parent onenter=chat_box_entry params= reset_focus_on_hide=true enter_loose_focus=true prompt=> enter_recover_focus=true max_num_chars=256 menu_r= onchange= onchange_params= entry_type=text max_historic=40 fontsize=10 shadow=true shadow_x=1 shadow_y=1 shadow_color=0 0 0 255 shadow_outline=false backup_father_container_pos=false want_return=false color=255 255 255 255 render_layer=0 sizeref_eb=w` |  |
| `edit_box_widget_2` | R | group | `posref=TL TL text_x=0 text_y=0 text_ref=BL BL child_resize_h=true multi_line=false x=0 y=0 w=0 h=0 sizeref= id=eb posparent=parent onenter=chat_box_entry params= reset_focus_on_hide=true enter_loose_focus=true prompt=> enter_recover_focus=true max_num_chars=256 menu_r= onchange= onchange_params= entry_type=text max_historic=40 fontsize=10 shadow=true shadow_x=1 shadow_y=1 shadow_color=0 0 0 255 shadow_outline=false backup_father_container_pos=false want_return=false color=255 255 255 255` |  |
| `box_widget` | R | group | `render_layer=0 posref=TL TL x=0 y=0 w=64 h=16 id= posparent=parent sizeref=` |  |
| `frame_widget` | R | group | `posref=TL TL x=0 y=0 w=64 h=16 id= posparent=parent sizeref=` |  |
| `border_select_widget` | R | group | `posref=TL TL x=0 y=0 w=64 h=16 id= posparent=parent sizeref= alpha=255 render_layer=0` |  |
| `inner_thick_border` | R | group | `id=inner_thick_border posparent=parent` |  |
| `modal_border` |  | view:bitmap | `posparent=parent` |  |
| `combo_box_def1` | R | instance:box_widget view:bitmap view:text ctrl:button |  |  |
| `button_ok_cancel` | R | group | `id=ok_cancel ok_text=uittOK cancel_text=uittCancel posparent=parent posref=BM TM onclick_ok= onclick_ok_param= onclick_cancel= onclick_cancel_param= x=0 y=0` |  |
| `html_text_button` | R | group:html_input_offset | `id= text= posparent=parent posref=TL TL onclick= onclick_param= x=0 y=0 active=true wmin=0` |  |
| `html_text_button_look2` | R | group:html_input_offset | `id= text= posparent=parent posref=TL TL onclick= onclick_param= x=0 y=0` |  |
| `html_text_button_look3` | R | group:html_input_offset | `id= text= posparent=parent posref=TL TL onclick= onclick_param= x=0 y=0` |  |
| `html_text_button_look4` | R | group | `id= text= posparent=parent posref=TL TL onclick= onclick_param= x=0 y=0` |  |
| `help_def_bricks` |  | variable:sint32 | `index= id=` |  |
| `template_mp_stat` |  | group | `id= x=0 y=-2 posparent=text posref=` |  |
| `html_form_select_widget` | R | group:combo_box | `id=select` |  |
| `html_hr` | R | group |  |  |
| `html_form_select_box_menu_widget` | R | group:menu | `id=sb` |  |
| `html_meter` | R | group | `id=meter w=0 h=0 active=true border_x2=0 bgtexture=blank.tga bgcolor=0 0 0 255 value_w=0 value_texture=blank.tga value_color=100 100 100 100` |  |
| `html_progress` | R | group | `id=meter w=0 h=0 active=true border_x2=0 bgtexture=blank.tga bgcolor=0 0 0 255 value_w=0 value_texture=blank.tga value_color=100 100 100 100` |  |

### macros.xml

| Template | R | Root | Parameters | Required |
|---|---|---|---|---|
| `teditcmd` | R | group:container_modal | `id= db_sel_cat= db_sel_act= db_sel_1p= db_sel_2p= db_disp_1p= db_disp_2p=` |  |
| `tk_line` | R | group | `posparent=parent posref=TL TL h=14 id= lineid=` |  |
| `t_all_keys` |  | group:container | `id= title=` |  |
| `element_macro` | R | group | `posparent=parent posref=TL TL w=392 h=30 id=` |  |
| `macro_command` | R | group | `posparent=parent posref=TL TL w=412 h=20 id=` |  |
| `icon_sheet` |  | group | `id= posparent=parent posref=TL TL x=0 y=0 w=0 h=26` |  |

### map.xml

| Template | R | Root | Parameters | Required |
|---|---|---|---|---|
| `landmark_row_icon` | R | group | `id= posref=TL TL sizeref=w posparent=parent x=0 y=0 w=24 h=18 icon_id=icon icon_x=0 icon_y=-4 icon_color=80 80 80 255 icon_texture=lm_user.tga` |  |
| `lm_search_result` | R | group | `active=true id= x=0 y=0 w=0 h=17 posparent=parent posref=TL TL hardtext= fontsize=10 y_text=-2 onclick_l=lua params_l= tooltip= index=0` |  |

### out_v2_appear.xml

| Template | R | Root | Parameters | Required |
|---|---|---|---|---|
| `char_var_dec` |  | variable:sint64 | `id=#id` |  |
| `but_slider` | R | group | `posref=TL TL x=0 y=0 w=180 h=48 id= posparent=parent sizeref= value= max=` |  |
| `slider` | R | group | `posref=TL TL x=0 y=0 w=180 h=48 id= posparent=parent sizeref=` |  |
| `appearmttslider` |  | instance:slider ctrl:scroll | `nb= id= posparent=parent posref=TL TL x=0 y=0` |  |
| `job_border` |  | group | `posref=TL TL x=0 y=0 w=0 h=52 id= posparent=parent sizeref=w` |  |
| `job_result` |  | group | `posref=TL TL x=0 y=0 w=52 h=188 id= posparent=parent sizeref=` |  |
| `job_frame` |  | view:bitmap | `posparent=parent` |  |
| `t_keyset` | R | group | `id= posref=TL TL posparent=parent tooltip=` |  |
| `t_keyseparator` | R | group | `id= posref=TL TL posparent=parent` |  |
| `t_mainland` | R | group | `id= posref=TL TL posparent=parent` |  |

### out_v2_select.xml

| Template | R | Root | Parameters | Required |
|---|---|---|---|---|
| `char_slot_view` |  | scene3d | `posparent=parent posref=TL TL id= dblink= x=0 y=-3` |  |
| `empty_slot_view` |  | scene3d | `posparent=parent posref=TL TL id= dblink= x=0 y=-3` |  |

### out_v2_widgets.xml

| Template | R | Root | Parameters | Required |
|---|---|---|---|---|
| `outgame_popup` |  | view:bitmap | `posparent=parent sizeref=wh` |  |
| `outgame_black_back` |  | view:bitmap | `posparent=parent sizeref=wh color=0 0 0 128 x=x y=y` |  |
| `box_widget` | R | group | `posref=TL TL x=0 y=0 w=64 h=16 id= posparent=parent sizeref= render_layer=0` |  |
| `combo_box_def1` | R | instance:box_widget view:bitmap view:text ctrl:button | `render_layer=0` |  |
| `html_text_button` | R | group | `id= text= posparent=parent posref=TL TL onclick= onclick_param= x=0 y=0 frozen=false` |  |

### outgame_appear.xml

| Template | R | Root | Parameters | Required |
|---|---|---|---|---|
| `slider` | R | group | `posref=TL TL x=0 y=0 w=136 h=8 id= posparent=parent sizeref=` |  |
| `appearmttslider` |  | instance:slider ctrl:scroll | `nb= id= posref=TL TL x=28 y=16` |  |
| `colthes_color` |  | group | `id= title= dblink= posref=TL TL posparent=parent x=0 y=32` |  |
| `display_text` | R | group | `posparent=parent x=0 y=0 w=128 h=16 posref=TL TL id= title= color=` |  |

### outgame_career.xml

| Template | R | Root | Parameters | Required |
|---|---|---|---|---|
| `caracs_max` |  | group | `posparent=parent x=0 y=0 w=290 h=24 posref=TL TL id= carac= score= value_carac= value_score= color=` |  |
| `caracs_reg` |  | group | `posparent=parent x=0 y=0 w=290 h=24 posref=TL TL id= carac= score= value_carac= value_score= color=` |  |

### outgame_connect.xml

| Template | R | Root | Parameters | Required |
|---|---|---|---|---|
| `window_border2` |  | view:bitmap | `posparent=parent` |  |

### outgame_select.xml

| Template | R | Root | Parameters | Required |
|---|---|---|---|---|
| `select_slot` |  | ctrl:button view:text | `posparent=parent posref=TL TL x=16 y=0 w=128 h=20 id=` |  |
| `window_border` |  | view:bitmap | `posparent=parent` |  |

### outgame_summary.xml

| Template | R | Root | Parameters | Required |
|---|---|---|---|---|
| `sum_caracs` |  | group | `posparent=parent x=0 y=0 w=128 h=16 posref=TL TL id= title= max= reg= color=` |  |

### outgame_widgets.xml

| Template | R | Root | Parameters | Required |
|---|---|---|---|---|
| `modes` |  | ctrl:button view:bitmap link | `id= posparent=parent posref=TL TL x=0 y=0 w=40 h=28 onlist_modal= restore_value= mode_min= mode_max=` | `tx_normal`, `tx_pushed` |
| `SNH` |  | group:select_number | `id= value= loop=true min=0 max=9 posparent=parent posref=MM MM x=0 y=0 w=26 h=16 delta=1` |  |
| `SNV` |  | group:select_number | `id= value= loop=true min=0 max=9 posparent=parent posref=MM MM x=0 y=0 w=16 h=40 delta=1` |  |
| `inner_thin_border` | R | view:bitmap | `posparent=parent` |  |
| `chat_box` | R | group:scroll_text | `posparent=parent posref=TL TL x=0 y=0 w=0 h=64 sizeref= min_height=64 max_height=256 maxelements=100 chat=false` | `id` |
| `edit_box_widget` | R | group | `posref=TL TL text_x=0 text_ref=BL BL child_resize_h=true multi_line=true x=0 y=0 w=0 h=0 sizeref= id=eb posparent=parent onenter=chat_box_entry params= reset_focus_on_hide=true enter_loose_focus=true prompt=> max_num_chars=256 menu_r= onchange= onchange_params= entry_type=text max_historic=40 fontsize=12` |  |
| `box_widget` | R | group | `posref=TL TL x=0 y=0 w=64 h=16 id= posparent=parent sizeref=` |  |
| `inner_thick_border` | R | group | `id=inner_thick_border posparent=parent` |  |
| `window_border_black` |  | view:bitmap | `posparent=parent` |  |
| `modal_border` |  | view:bitmap | `posparent=parent` |  |

### outpost.xml

| Template | R | Root | Parameters | Required |
|---|---|---|---|---|
| `t_outpost_stat_link` |  | link | `id= db=` |  |
| `t_outpost_stat_link_desc` |  | link | `id= db=` |  |
| `t_outpost_stat` |  | view:text instance:text_tt instance:t_outpost_stat_link | `id= posref=TL TL posparent=parent x=0 y=0 db= index=` |  |
| `t_outpost_time_zone_selector` |  | group | `id= posparent= x=0 x_check_box=%outpost_title2_maxw` |  |
| `t_om_line` |  | group link | `id= index= x=0 posref=BL TL posparent=parent owned=` |  |
| `t_outpost_manager` |  | group | `id= posref=TL TL x=0 y=0 w=450 h=320` |  |
| `t_outpost_wanted_def_period_0` |  | view:outpost_title | `id= outpost_db=` |  |
| `t_outpost_wanted_def_period_1` |  | view:outpost_title instance:text_tt ctrl:text_button_16 link | `id= outpost_db=` |  |
| `t_outpost_info` |  | group | `id= outpost_db= type= x=0 y=0` |  |
| `t_spawned_squad_line` |  | group link | `id= index= posref=BL TL posparent=parent x=0` |  |
| `t_training_squad_line` |  | group link | `id= index= posref=BL TL posparent=parent x=0` |  |
| `t_squad_list` |  | group | `id= x=0 y=0 posparent=parent posref=TL TL squad_template= firstindex=0 header= tooltip=` |  |
| `t_outpost_building` |  | group | `id= posref= posparent= sizeparent=parent x=0 y=0 index=` |  |
| `t_ss_line` |  | group ctrl:button link | `id= index= x=0 posref=BL TL posparent=parent` |  |

### phrase.xml

| Template | R | Root | Parameters | Required |
|---|---|---|---|---|
| `tips_skill` | R | group | `posparent=parent posref=TL TL h=30 id= skillid=` |  |
| `template_phrase_progression_section` | R | group | `posparent=parent id=` |  |
| `template_phrase_action_icon_list` |  | group:list_sheet_icon_phrase view:bitmap link | `id= dbentry=` |  |
| `template_phrase_action_text_list` |  | group:list_sheet_text_phrase view:bitmap link | `id= dbentry=` |  |
| `ctrl_phrase_select_icon` |  | ctrl:sheet link | `posparent=parent posref= x=0 y=0 index= id=` |  |
| `ctrl_phrase_param` |  | view:bitmap ctrl:sheet | `id= index= paramindex= posparent= x=4 y=0` |  |
| `ctrl_phrase_main` |  | view:bitmap ctrl:sheet view:text instance:ctrl_phrase_param | `posref= posparent=parent x=0 y=-2 index= id=` |  |
| `box_widget_color` | R | group | `posref=TL TL x=0 y=0 w=64 h=16 id= posparent=parent sizeref= color=` |  |
| `ctrl_combat_restrict` |  | ctrl:sheet | `posparent=parent posref= x=0 y=0 index= id=` |  |
| `phrase_faber_def_build_mps` |  | variable:sint32 | `index= id=` |  |
| `faber_item_req` |  | group | `posref= posparent=parent x=0 y=0 item_req= id=` |  |
| `template_mp_faber_stat` |  | group | `id= x=0 y=-2 posparent=item_result posref=` |  |
| `active_link` | R | group | `posparent=parent posref=TL TL h=32 id= x=0 y=0 index=` |  |

### player.xml

| Template | R | Root | Parameters | Required |
|---|---|---|---|---|
| `jauges_player` |  | view:bar3 ctrl:tooltip | `x=0 y=0 posref=TR TR` |  |
| `jauge_score` |  | group instance:text_tt | `posparent=parent x=0 y=0 h=16 posref=TL TL id= w=156 color= color_gray= text= val= maxval= val_bar= tooltip=` |  |
| `t_current_action_bar` |  | group | `id= x= y= posref=TL TL tooltip_parent= tooltip_special_parent= active=true` |  |
| `t_pvp_tag_button` |  | ctrl:button link | `id= tx= mode=` |  |
| `t_text_bonus` |  | group | `id= x= y=` |  |
| `pa_template` |  | group:container link | `index= beast_db_entry= bars_entry= startitem= bag_path=` |  |
| `animal_inventory_template` |  | group:inv_container link tree | `id= title= info_entry= bag_entry= icon_db=` |  |

### profile.xml

| Template | R | Root | Parameters | Required |
|---|---|---|---|---|
| `profile_line` |  | view:text group:emoji_text | `id= label=` |  |
| `profile_field` |  | view:text group:hbox | `id= label= emoji=true` |  |
| `profile` |  | api | `id= player= own=true title=Profile:getOwnTitle on_title=Profile:openTitles()` |  |

### r2_logic_entities.xml

| Template | R | Root | Parameters | Required |
|---|---|---|---|---|
| `template_label_menu_border` | R | group | `active=true id= x=0 y=0 sizeref= w= h= posparent= posref= w_label=0 w_combo=0 hardtext= on_change_params= y_text=4` |  |
| `menus_list_template` | R | group | `posref=TL TL posparent= active=true id= sizeref=wh w=0 h=0 x=0 y=0 title= label1= label2= params_right= params_left= remove_pair= col_pushed= params_over=` |  |
| `menus_list_template_bis` | R | group | `posref=TL TL posparent= active=true id= sizeref=wh w=0 h=0 x=0 y=0 title= label1= label2= params_right= params_left= remove_pair= col_pushed= params_over= on_change_params=` |  |
| `two_menu_template` | R | group | `id= posparent= sizeref=w posref=TL TL x=0 y=0 w=0 h=25 params_left= params_right= params_over=` |  |
| `two_menu_trash_template` | R | group | `active=true id= posparent= sizeref=w posref=TL TL x=0 y=0 w=0 h=25 params_left= params_right= remove_pair= col_pushed=255 255 255 255 params_over=` |  |
| `menu_trash_template` | R | group | `active=true id= posparent= sizeref=w posref=TL TL x=0 y=0 w=0 h=25 params_l= remove_menu= col_pushed=255 255 255 255 params_over=` |  |
| `template_edit_events` | R | group | `sizeref=w active=false w=0 id= col_pushed=200 150 0 255` |  |
| `template_edit_reaction` | R | group | `sizeref=w active=false w=0 h=440 id= col_pushed=120 45 185 255` |  |

### r2_triggers.xml

| Template | R | Root | Parameters | Required |
|---|---|---|---|---|
| `template_label_menu` | R | group | `active=true id= x=0 y=0 sizeref= w= h= posparent= posref= w_label=0 w_combo=0 hardtext= on_change_params= y_text=4 color_text=` |  |
| `template_label_menu_resize` | R | group | `active=true id= x=0 y=0 sizeref= w= h= posparent= posref= w_combo=0 hardtext= on_change_params= y_text=4` |  |
| `template_menu_label` | R | group | `active=true id= x=0 y=0 sizeref= w= h= posparent= posref= w_label=0 w_combo=0 hardtext= on_change_params= y_text=4` |  |
| `r2ed_triggers_button` | R | group | `id= x=0 y=0 active=true posref=BL BM posparent=parent icon= icon_over= icon_pushed= w=44 h=39 tooltip= color= col_over= col_pushed= offset_x=0 offset_y=0 onclick_l= params_l=` |  |
| `element_template` | R | group | `id= posref= x= y= hardtext= select_elt= open_elt_editor= max_min_elt= remove_elt= col_over= col_pushed= multi_max_line=3` |  |
| `sequence_tab_template` | R | ctrl:tab_button_sequence | `active=true id= posparent= posref= hardtext= group= col_pushed= params_l=` |  |
| `sequence_elements_template` | R | group | `active=true id= new_elt= new_elt_text= elt_order_text= up_elt= down_elt= max_min_elts= x=10 y=-30 posparent=parent posref=TL TL sizeparent=parent w=-10 h=-30 down_up_color= over_down_up_color=255 255 255 255` |  |
| `menu_button_template` | R | group | `id= sizeref=wh posparent=parent posref=TL TL x=0 y=0 w=0 h=0 params_l= params_over= color_text=` |  |
| `r2ed_triggers_little_button` | R | group | `id= x=0 y=0 active=true posref=BL BM posparent=parent icon= icon_over= icon_pushed= w=44 h=39 tooltip= color= col_over= col_pushed= offset_x=0 offset_y=0 onclick_l= params_l=` |  |
| `window_sequence_template` |  | ctrl:button_ok group ctrl:button instance:r2ed_triggers_button | `new_seq= new_seq_text= remove_seq= open_seq_editor= seq_color= over_seq_color= repeat_seq= right_seq= left_seq= on_change=` |  |
| `back_widget` | R | group | `posref=TL TL x=0 y=0 w=0 h=0 id= posparent=parent sizeref=wh color= texture=` |  |
| `h_label_combo_box_resize` | R | group | `active=true id= x=0 y=0 w=195 sizeref=w w_label= w_combo= posparent= posref= hardtext= on_change_params=` |  |
| `template_edit_activity` | R | group | `sizeref=w active=false w=0 h=200 id= col_pushed=200 120 80 255` |  |
| `h_label_edit_box_scroll` | R | group | `active=true id= sizeparent= sizeref= h=20 x=0 y=0 posparent= posref= hardtext= w= w_label= w_box= fontsize=12 max_num_chars=100 h_min= onenter=lua params= onchange=lua onchange_params= on_focus_lost=lua on_focus_lost_params=` |  |
| `template_edit_chat` | R | group | `sizeref=w active=false w=0 h=315 id= col_pushed=120 150 140 255` |  |
| `mini_activity` |  | group | `active=true id= x=0 y=0 posref=BL BM posparent=parent` |  |

### r2ed.xml

| Template | R | Root | Parameters | Required |
|---|---|---|---|---|
| `r2ed_bad_pos_icon` | R | group:in_scene | `id=bad_pos posref=BL BM posparent=parent` |  |
| `r2ed_command_button` | R | group | `id=command_button caption=go ah=lua ah_params=debugInfo('no ah params defined')` |  |
| `r2ed_filelist_entry` | R | group | `text=unknown id= params_l=` |  |
| `r2ed_tool` | R | group | `id= x=0 y=0 active=true posref=BL BM posparent=parent icon= icon_over= icon_pushed= w=44 h=39 tooltip= on_tooltip= on_tooltip_params= offset_x=0 offset_y=0 onclick_l= params_l= icon_disabled=blank.tga border_select_tex=r2ed_tool_border_select.tga corner_select_tex=r2ed_tool_corner_select.tga tooltip_parent= tooltip_posref=auto` |  |
| `named_r2ed_tool` |  | group | `id= x=0 y=0 active=true posref=BL BL posparent= icon= icon_over= icon_pushed= w=44 h=39 tooltip= onclick_l= params_l= text_color=255 255 255 255 fontsize=15 text=` |  |
| `bbox_slider` |  | group | `id=bbox_slider` |  |
| `controlled_entity` |  | group | `posref=BL BL posparent=parent` | `db_entry`, `id` |
| `r2_menu_button` | R | group | `id=but bitmap=brick_default.tga size=24` |  |
| `r2_keyname` | R | group | `id= hardtext=` |  |
| `label_slider` |  | group | `id= active=true posparent= w=95 y=-5 h= tooltip= hardtext= params= end_params= cancel_params= max=` |  |
| `button_random_add_list` | R | group | `id= posparent= onclick_random= onclick_random_param= onclick_add_list= onclick_add_list_param= tooltip_ok= posref=BL TL x=0 y=-10` |  |
| `label_edit_box` |  | group | `active=true id= x=0 y=0 posparent= posref= w= hardtext= fontsize=10 onenter=lua params= onchange=lua onchange_params= on_focus_lost= on_focus_lost_params= max_num_chars=6 entry_type=text` |  |
| `label_combo_box` |  | group | `active=true id= x=0 y=0 posparent= posref= w= fontsize=10 hardtext= on_change_params= combo_box_y=-2` |  |
| `label_two_combo_box` | R | group | `active=true id= x=0 y=0 posparent= posref= hardtext=` |  |
| `label_two_combo_edit_box` |  | group | `active=true id= x=0 y=0 posparent= posref= hardtext=` |  |
| `label_two_combo_edit_box_slider` |  | group | `active=true id= x=0 y=0 posparent= posref= hardtext= params= end_params= cancel_params=` |  |
| `label_combo_box_slider` |  | group | `active=true id= x=0 y=0 posparent= posref= hardtext= on_change_params= params= end_params= cancel_params=` |  |
| `add_sets` |  | group | `edit_text= combo_text= hardtext= add_params= update_params= remove_params= params_l= random_params=` |  |
| `r2ed_select_bar_button` | R | group | `id= onclick_l= params_l= onclick_r= params_r=` |  |
| `r2ed_mini_tool` | R | group | `id= onclick_l= params_l= onclick_r= params_r= posref=BL BL posparent=parent size=20` |  |

### r2ed_acts.xml

| Template | R | Root | Parameters | Required |
|---|---|---|---|---|
| `ecosystem_template` | R | group | `id= h=0 x=0 y=0 posparent= posref= w=0 params_l= hardtext= wmin=160 tx_ecosystem= tx_ecosystem_pushed= text_color= col_over= tooltip=` |  |
| `template_line` |  | group:list | `id= h=` |  |
| `template_lines` |  | group:list | `id= posref=TL TL` |  |
| `act_button_template` | R | group | `id= active=true h= w=0 posparent= posref= sizeref=w h_button= w_button= x_button= y_button= x=0 y=0 h_button_texture= w_button_texture= x_button_texture= y_button_texture= icon= tooltip= scale= scale_over=true color=0 0 0 255 selected_color=255 0 0 255 col_over= group_params_l= params_l= over_active=true back_texture=blank.tga back_color=0 0 0 255` |  |
| `previous_loc_template` | R | group | `id= active=true x=0 y=0 h= w=0 posparent= posref= sizeref=w x_act= y_act= h_act= w_act= sizeref_act= h_button= w_button= x_button= y_button= h_button_texture= w_button_texture= x_button_texture= y_button_texture= icon= tooltip= scale= scale_over=true color=0 0 0 255 selected_color=255 0 0 255 col_over= group_params_l= params_l= over_active=true back_texture=blank.tga back_color=0 0 0 255 w_text= x_text= h_text= y_text=` |  |
| `entry_point_template` | R | group | `id= h=0 posparent=` |  |
| `image_island_template` | R | group | `id= h=0 w=0 x=0 y=0 espace= posref=TL TL posparent=parent params_l=` |  |

### r2ed_scenario.xml

| Template | R | Root | Parameters | Required |
|---|---|---|---|---|
| `rollout_bar` | R | group | `posref=TL TL posparent=parent caption= y=0 content_name= color=255 255 255 255 global_color=true` |  |
| `form_bar` | R | group | `posref=TL TL posparent=parent caption= y=0 color=255 255 255 255 global_color=true` |  |
| `r2ed_act_tree` |  | group:tree | `id= posparent=parent posref=TL TL x=0 y=0` |  |
| `r2ed_act_macro_tree` |  | group:tree | `id= posparent=parent posref=TL TL x=0 y=0` |  |
| `level_template` |  | group | `id= w=50 h=30 posparent=parent posref=TL TL x=0 y=0 hardtext=50 color=92 92 201 255 color_pushed=112 112 221 255` |  |
| `r2ed_plot_item` |  | group | `posref=TL TL posparent=parent y=-4` | `id`, `index`, `value` |
| `r2ed_property_sheet_plot_item` | R | group | `posref=TL TL posparent=parent y=-2` | `id` |

### ring_window.xml

| Template | R | Root | Parameters | Required |
|---|---|---|---|---|
| `header_but` |  | group:header_entry | `text=toto id= target= w=64 criterion= color=%rap_col_odd_color tooltip= handler=RingAccessPoint:headerLeftClick on_resize=lua on_resize_params=RingAccessPoint:onResize()` |  |
| `rap_number` | R | group | `text= id=` |  |
| `rap_text` | R | group | `text= id=` |  |
| `rap_text_centered` | R | group | `text= id=` |  |
| `rap_bitmap` | R | group | `text= id=` |  |
| `rap_rating` | R | group | `id= w=100 h=15` |  |
| `rap_select_line` | R | group | `id= params_l=RingAccessPoint:onLineLeftClick() params_r=RingAccessPoint:onLineRightClick() params_dblclick_l=RingAccessPoint:onLineLeftDblClick() on_tooltip_params=RingAccessPoint:onLineSessionTooltip() tooltip=uiRAP_HowToJoin` |  |
| `rap_column` |  | group | `id= align=L col_posref=TL TL posref=TL TL` |  |
| `r2_button` | R | group | `id= x=0 y=0 active=true posref=BL BM posparent=parent icon= icon_over= icon_pushed= w=44 h=39 tooltip= color= col_over= col_pushed= offset_x=0 offset_y=0 onclick_l= params_l=` |  |
| `label_toggle_button` | R | group | `active=true id= x=0 y=0 posparent=parent posref=TL TL w=256 hardtext= fontsize=10 y_text=-2 onclick_l=lua params_l= tooltip=` |  |
| `r2ed_sep` |  | group | `id=` |  |
| `rollout_bar` | R | group | `posref=TL TL posparent=parent caption= y=0 color=255 255 255 255 global_color=true` |  |
| `score_template` |  | group | `active=true id= x=0 y=0 posparent= posref= hardtext= on_change_params= params= end_params= cancel_params=` |  |
| `average_score_template` |  | group | `active=true id= x=0 y=0 posparent= posref= hardtext= on_change_params= params= end_params= cancel_params=` |  |

### rygif_player.xml

| Template | R | Root | Parameters | Required |
|---|---|---|---|---|
| `rygif_player` | R | group | `render_layer1=1 render_layer2=2 tooltip= w=40 h=40 stop_play= texture_img= x=0 y=0 stop_play_x=0 stop_play_y=0 lua_left_function= lua_over_function= lua_right_function= ctrl_active=true` | `id` |

### ryzhome_toolbar.xml

| Template | R | Root | Parameters | Required |
|---|---|---|---|---|
| `t_webig_ryzhome_button` |  | ctrl:button view:bitmap |  | `id`, `params_l`, `rot`, `texture`, `tooltip`, `tx_normal`, `x`, `y` |

### taskbar.xml

| Template | R | Root | Parameters | Required |
|---|---|---|---|---|
| `modes` |  | ctrl:button link | `id= posparent=parent posref=TL TL x=0 y=0 w=42 h=28 texture= desk_value=` |  |
| `mk_icon_text` |  | group | `id= posparent=parent posref=TL TL x=0 y=0 w=128 h=24 hardtext= hardtext_pushed= button_type=push_button db= onclick_l= params_l= tx_normal= tx_pushed= c=255 255 255 255 tooltip= tooltip_pushed= alpha_pushed=192` |  |
| `mk_icon_text_toggle` |  | instance:mk_icon_text link | `id= posparent=parent posref=TL TL x= y= w=128 h=24 hardtext= hardtext_pushed= db= onclick_l= params_l= tx_normal= tx_pushed= button_type=toggle_button c= tooltip= tooltip_pushed=` |  |
| `mk_icon` |  | group | `id= posparent=parent posref=TL TL x=0 y=0 w=24 h=24 tooltip= tooltip_pushed= onclick_l= params_l= tx_normal= tx_pushed= button_type=push_button db= alpha_pushed=192` |  |
| `mk_icon_toggle` |  | instance:mk_icon link | `id= posparent=parent posref=TL TL x=0 y=0 w=24 h=24 tooltip= tooltip_pushed= onclick_l= params_l= tx_normal= tx_pushed= button_type=toggle_button db=` |  |
| `t_mode_button` |  | ctrl:button | `id= x=0 y=0` |  |
| `win_menus` |  | view:bitmap ctrl:button | `id= posparent=parent posref=TL TL x=0 y=0 w=50 h=18 nb=` | `tooltip`, `tx` |
| `special_border` |  | view:bitmap link | `posparent=parent` | `color` |
| `win_button` |  | group | `id= posparent=parent posref=TL TL x=0 y=0 sizeref=w w=0 h=14 pushflag= win_name=` | `color`, `text` |
| `win_button_grayed` |  | group | `id= posparent=parent posref=TL TL x=0 y=0 sizeref=w w=0 h=14 pushflag= win_name= test_grayed=%false color= color_grayed=` | `text` |

### tp_interface.xml

| Template | R | Root | Parameters | Required |
|---|---|---|---|---|
| `webig_inv_item_artefact` | R | group | `ql0= ql1= ql2= q0= q1= q2= q3= q4= q5= q6= q7= o0= o1= o2= o3= o4= o5= o6= o7= render_layer1=1 render_layer2=2 render_layer3=3 render_layer4=4 w=43 img1=token_basic.tga img2= img3= tooltip= quality= quantity= overlay= text= text2= color=255 255 255 255 gc1=true gc2=true color2=255 255 255 255 slotbg=w_slot_item.tga slotbg_gc=true bg=blank2.tga tx_normal=blank.tga tx_pushed=blank.tga tx_over=blank.tga ctrl_color=0 0 0 0 col_over=255 255 255 50 col_pushed=255 255 255 0 params_over= params_l= params_r= x=0 y=0` | `id` |
| `typo_ryzom_artefact` | R | group | `typo=typo posref=TL TL posparent= x=0 y=0 render_layer=3 t0= t1= t2= t3= t4= t5= t6= t7= gc=false` | `id` |

### webig_widgets.xml

| Template | R | Root | Parameters | Required |
|---|---|---|---|---|
| `webig_3dbulle_L` | R | group:in_scene_bubble | `id=` |  |
| `webig_list_sheet` | R | group | `db= w=200 y=-10 x=10` |  |
| `webig_frame_borderless` | R | group:container | `w=200 h=200 x=0 y=0 movable=true params_l= params_r= header_active=true` |  |
| `webig_frame_skin_modal` | R | group:container | `w=200 h=200 x=0 y=0` |  |
| `money_tmpl` | R | group | `posparent=parent x=0 y=0 w=110 h=32 posref=TL TL id= value=? icon=money_32.tga tooltip=uittPlayerMoney` |  |
| `webig_bot_chat_buy` | R | group:container | `title=uiBuy tooltip=Dappers icon_points=money_seve.tga buyto_text=uiBuyFrom buyto_name=?` | `id` |
| `webig_bot_chat_buy_item` | R | group:container | `id= money_tooltip=uiDappers money_icon=money_seve.tga onclick= infosclick= infos_text=uiTS_Items ok_text=uiBuy tooltip_ok= x=0 y=0` |  |
| `webig_inv_item` | R | group | `line_maxw=40 ql0= ql1= ql2= ql3= q0= q1= q2= q3= q4= q5= q6= q7= o0= o1= o2= o3= o4= o5= o6= o7= render_layer1=1 render_layer2=2 render_layer3=3 render_layer4=4 w=43 img1=token_basic.tga img2= img3= img4= tooltip= quality= quantity= overlay= text= text2= color=255 255 255 255 gc1=true gc2=true color2=255 255 255 255 slotbg=w_slot_item.tga slotbg_gc=true bg=blank2.tga tx_normal=blank.tga tx_pushed=blank.tga tx_over=blank.tga ctrl_color=0 0 0 0 col_over=255 255 255 50 col_pushed=255 255 255 0 params_over= params_l= params_r= x=0 y=0` | `id` |
| `html_push_button` | R | group | `id= texture= posparent=parent posref=TL TL onclick= onclick_param= x=0 y=0` |  |
| `lesson_template` | R | group | `bg=storyline_lesson_bg bg_color=255 255 255 255 script=0 parent=0 open_script=false check_color=255 255 255 200 over=80 pushed=90 waiting=true started=false finished=false event= lesson=` | `id` |
| `webig_button` | R | group | `w=100 h=20 x=0 y=0 text=OK quantity= fontsize=12 shadow=true color_text=255 255 255 255 tooltip= bg=grey_0.tga bg_color=255 255 255 255 normal=blank.tga pushed=blank.tga over=blank.tga color=255 255 255 0 color_over=255 255 255 55 color_pushed=255 255 255 100 params_l=` | `id` |
| `title_template` | R | group | `color=255 0 0 200 icon= text= tooltip= titleid= enable=true` | `id` |
| `webig_inv_item_shape` | R | group | `shape=tr_mo_dag.shape fx=aura_divinity.ps text= text_y=0 fontsize=18 bg_color=0 0 0 0 text_color=255 255 255 255 color_over=255 255 255 50 cam_pos=-2.0 0 0.5 rotz=0.017 dist=0.005 roty=0.005 roty_min=-80 roty_max=10 dist_min=1.2 dist_max=2 shape_pos=0 0 -0.5 shape_rot=0 0 0.7 fx_pos=0 0 -0.89 fx_rot=0 0 0 tooltip= w=600 h=400 params_l=` |  |
| `ark_empty_slot_view` | R | group | `posparent=parent posref=TL TL id= cam_pos=0 24.5 -0.2 cam_tar=0.0 26.5 0.0 shape_pos=0 26 0.1 shape2_pos=0 25.5 0.1 shape_rot=0 0 0 shape2_rot=0 0 0 h=150 w=150 x=0 y=0 shape=empty.shape shape2= tooltip= params_l= params_over=` |  |
| `typo_ryzom` | R | group | `typo=typo posref=TL TL posparent= x=0 y=0 render_layer=3 t0= t1= t2= t3= t4= t5= t6= t7= gc=false` | `id` |
| `webig_browser_no_header` | R | group:container | `home= w=480 h=400 pop_max_w=2000 pop_max_h=2000 pop_min_w=64 pop_min_h=32 browse_redo= browse_undo= browse_refresh= resizer=true global_color=true global_color_over=true` | `bg_color` |
| `ark_stage_edit_html` | R | group:html | `id=html home= browse_redo= browse_undo= browse_refresh= bg_color=0 0 0 255 sizeref=w h_offset=-2 w_offset=-2 h=75 w= x=0 y=0 space=0.1 scrollbar=.9` |  |
| `ark_stage_webig_html` | R | group:html | `id=html w=390 h=65 home= browse_redo= browse_undo= browse_refresh= bg_color=0 0 0 255` |  |
| `ark_editor_stage_edit_html` | R | group:webig_html | `id=html home= browse_redo= browse_undo= browse_refresh= bg_color=0 0 0 255` |  |
| `ark_form_select_widget` | R | group:combo_box | `id=select` |  |
| `ark_char3d_preview` | R | group | `id=ark_char3d_preview w=800 h=600 db=ARK_LESSON_CHAR3D ig= interact=true` |  |

### widgets.xml

| Template | R | Root | Parameters | Required |
|---|---|---|---|---|
| `bc_border_text` | R | group | `posref=TM TM posparent=parent x=0 y=-20 w=-4` | `id` |
| `bc_border_text2` | R | group | `posref=TM TM posparent=parent x=0 y=0 w=-4` | `id`, `text_id` |
| `inner_thin_border_group` | R | group | `posparent=parent inherit_gc_alpha=false posref=BL BL w=0 h=0` |  |
| `emoji_button` |  | ctrl:button | `id=emoji field=` |  |
| `string_cursor` | R | group | `id=` |  |
| `string_cursor_hardware` | R | group | `id=` |  |
| `in_scene_user_info` | R | group:in_scene_user_info | `id=` |  |
| `in_scene_user_info_back` | R | group:in_scene_user_info | `id=` |  |
| `forage_source` | R | group:in_scene_user_info | `id=` |  |
| `in_scene_flying_text` | R | group:in_scene_user_info | `id=` |  |
| `3dbulle_L` | R | group:in_scene_bubble | `id= hardtext=uiTestDialogue` |  |
| `dyn_3dbulle_L` | R | group:in_scene_bubble | `id=` |  |
| `3dIA_R` |  | group:container | `id=` |  |
| `3dIA_L` |  | group:container | `id=` |  |
| `menu_separator` | R | group |  |  |
| `menu_separator_empty` | R | group |  |  |
| `menu_checkbox` | R | group | `onclick_l= params_l=` |  |
| `argent` |  | group | `posparent=parent x=0 y=0 w=110 h=16 posref=TL TL id= tooltip=uittPlayerMoney` | `value` |
| `elyps` |  | group | `posparent=parent x=0 y=0 w=110 h=16 posref=TL TL id= tooltip=uittPlayerElyps active=true` | `value` |
| `skill_points_widget` |  | group instance:text_tt | `posparent=parent sizeref=w posref=TL TL x=0 y=0 id= fontsize_text=10 fontsize_number=10 hardtext=uiSkillPoints tooltip= global_color=true` | `value` |
| `skill_points_widget2` |  | group | `posparent=parent posref=TL TL x=0 y=0 id= fontsize_text=10 fontsize_number=10 hardtext=uiSkillPoints` | `value` |
| `faction_points_widget` |  | group | `id= posref=TL TL posparent=parent x=0 y=0 sizeref=w sizeparent=parent w=0` |  |
| `org_points_widget` |  | group | `id= posref=TL TL posparent=parent x=0 y=0 sizeref=w sizeparent=parent w=0` |  |
| `ecosystem_points_widget` |  | group | `id= posref=TL TL posparent=parent x=0 y=0 sizeref=w sizeparent=parent w=0` |  |
| `SNH` |  | group:select_number | `id= value= loop=true min=0 max=9 posparent=parent posref=MM MM x=0 y=0 w=28 h=20 delta=1` |  |
| `SNV` |  | group:select_number | `id= value= loop=true min=0 max=9 posparent=parent posref=MM MM x=0 y=0 w=16 h=40 delta=1` |  |
| `inner_thin_border` | R | view:bitmap | `posparent=parent inherit_gc_alpha=false` |  |
| `chat_box` | R | group:scroll_text | `posparent=parent posref=TL TL x=0 y=0 w=0 h=64 sizeref= maxelements=200 chat=false` | `id` |
| `chat_box_mainchat` | R | group:scroll_text | `posparent=parent posref=TL TL x=0 y=0 w=0 h=0 sizeref= maxelements=200 chat=false` | `id` |
| `edit_box_widget` | R | group | `active=true posref=TL TL text_x=0 text_y=0 text_ref=BL BL child_resize_h=true child_resize_hmargin=0 multi_line=false x=0 y=0 w=0 h=0 sizeref= id=eb posparent=parent onenter=chat_box_entry params= reset_focus_on_hide=true enter_loose_focus=true prompt=> enter_recover_focus=true max_num_chars=255 menu_r= onchange=lua onchange_params=SearchCommand:search(getUICaller().id) entry_type=text max_historic=40 fontsize=10 shadow=true shadow_x=1 shadow_y=1 shadow_color=0 0 0 255 shadow_outline=false backup_father_container_pos=false want_return=false clear_on_escape=false color=255 255 255 255 continuous_text_update=false bg_texture=W_box_blank.tga on_focus_lost= on_focus_lost_params= max_float_prec=5 tooltip= tooltip_parent= negative_filter= render_layer=0` |  |
| `edit_box_widget_multiline` | R | group | `posref=TL TL text_x=0 text_y=0 text_ref=BL BL child_resize_h=true multi_line=true multi_min_line=0 x=0 y=0 w=0 h=0 sizeref= id=eb posparent=parent onenter=chat_box_entry params= reset_focus_on_hide=true enter_loose_focus=true prompt=> enter_recover_focus=true max_num_chars=10000 max_num_return=50 menu_r= onchange= onchange_params= entry_type=text max_historic=40 fontsize=10 shadow=true shadow_x=1 shadow_y=1 shadow_color=0 0 0 255 shadow_outline=false backup_father_container_pos=false want_return=false color=255 255 255 255 sizeref_eb=w render_layer=0 negative_filter=` |  |
| `box_widget` | R | group | `posref=TL TL x=0 y=0 w=64 h=16 id= posparent=parent sizeref= render_layer=0` |  |
| `frame_widget` | R | group | `posref=TL TL x=0 y=0 w=64 h=16 id= posparent=parent sizeref=` |  |
| `border_select_widget` | R | group | `posref=TL TL x=0 y=0 w=64 h=16 id= posparent=parent sizeref= alpha=255 render_layer=0` |  |
| `inner_thick_border` | R | group | `id=inner_thick_border posparent=parent` |  |
| `context_help_border` |  | group | `id=border w=12 h=9` |  |
| `text_tt` | R | ctrl:tooltip | `posparent= tooltip= tooltip_i18n= on_tooltip= on_tooltip_params= instant_help=true tooltip_parent=ctrl tooltip_posref=auto tooltip_special_parent=` |  |
| `modal_border` |  | view:bitmap | `posparent=parent` |  |
| `combo_box_def1` | R | instance:box_widget view:bitmap view:text ctrl:button | `render_layer=0` |  |
| `button_ok_cancel` | R | group | `id=ok_cancel ok_text=uittOK cancel_text=uittCancel posparent=parent posref=BM TM onclick_ok= onclick_ok_param= onclick_cancel= onclick_cancel_param= x=0 y=0 tooltip_ok= avoid_resize_parent=false` |  |
| `help_def_bricks` |  | variable:sint32 | `index=` |  |
| `help_def_req_bricks` |  | variable:sint32 | `index=` |  |
| `help_def_items` |  | variable:sint32 | `index=` |  |
| `template_mp_stat` |  | group | `id= x=0 y=-2 posparent=text posref=` |  |
| `template_info_mp_stats` |  | group | `id= posparent= dbcombo= cb_handler= cb_params=` |  |
| `template_info_list_brick` |  | group:#type | `type= id= posparent= param_deltax= force_keep= brickdb= sizeref=w child_resize_w=false child_resize_wmargin=0 line_maxw=170 multi_line_maxw_only=false xcost=215 auto_grayed=false global_color=true tx_normal=blank.tga` |  |
| `template_info_list_item` |  | group:#type | `type= id= posparent= force_keep= itemdb= auto_grayed=false` |  |
| `template_mission_prereq` |  | view:text view:text_id | `id= nb= posparent= posref= x=0 y=0` |  |
| `sheet_help` |  | group:container tree | `id= index=` |  |
| `tinv_nbslots_bulk_weight` |  | group | `id= inv_branch_nb=10000 inv_branch= inv_bulk_max= posparent=parent posref=TL TL x=0 y=0` |  |
| `tguildinv_nbslots_bulk_weight` |  | group | `id= inv_branch_nb=500 inv_branch= inv_bulk_max= posparent=parent posref=TL TL x=0 y=0 selected_chest=` |  |
| `tinv_item_list_filter` |  | ctrl:button view:bitmap link | `id= x=0 y=0 posref=BL BL posparent= dblink= texture= tooltip= inv_type=` |  |
| `tinv_item_list_icon_swap` |  | ctrl:button view:bitmap link | `id= x=0 y=0 posref=BL BL posparent= dblink= texture= tooltip= inv_type=` |  |
| `tinv_item_list` |  | group | `id= animal_status= inv_branch_nb=256 inv_branch= inv_type= start_item=0 posparent=parent posref=TL TL x=0 y=0 sizeparent=parent sizeref=wh w=0 h=0` |  |
| `check_box` |  | group | `id= posparent=parent posref=TL TL x=0 y=0 w=0 h=16 fontsize=10 hardtext= dblink= tooltip= global_color=true` |  |
| `html_form_select_widget` | R | group:combo_box | `id=select` |  |
| `html_text_button` | R | group | `id= text= posparent=parent posref=TL TL onclick= onclick_param= x=0 y=0 frozen=false` |  |
| `frozen_html_text_button` | R | group | `id= text= posparent=parent posref=TL TL onclick= onclick_param= x=0 y=0` |  |
| `h_label_edit_box` | R | group | `active=true id= h=20 x=0 y=0 posparent= posref= hardtext= w=87 w_label= w_box=50 fontsize=12 max_num_chars=6 entry_type=text multi_line=false onenter=lua params= onchange=lua onchange_params= on_focus_lost=lua on_focus_lost_params=` |  |
| `r2ed_combo_box` | R | instance:box_widget view:bitmap group ctrl:button |  |  |
| `h_label_combo_box` | R | group | `active=true id= x=0 y=0 w=195 w_label=95 w_combo=90 posparent= posref= hardtext= on_change_params=` |  |
| `webig_html` | R | group:webig_html | `id=html home= browse_redo= browse_undo= browse_refresh= bg_color=0 0 0 255` |  |
| `webig_html_noborder` | R | group:webig_html | `id=html home= browse_redo= browse_undo= browse_refresh= bg_color=0 0 0 255 x=0 y=0 h=0 w=0` |  |
| `webig_browser` | R | group:container | `home= w=480 h=400 pop_max_w=2000 pop_max_h=2000 pop_min_w=64 pop_min_h=32 browse_redo= browse_undo= browse_refresh= resizer=true global_color=true global_color_over=true` |  |
| `html_hr` | R | group |  |  |
| `html_form_select_box_menu_widget` | R | group:menu | `id=sb` |  |
| `html_meter` | R | group | `id=meter w=0 h=0 active=true border_x2=0 bgtexture=blank.tga bgcolor=0 0 0 255 value_w=0 value_texture=blank.tga value_color=100 100 100 100` |  |
| `html_progress` | R | group | `id=meter w=0 h=0 active=true border_x2=0 bgtexture=blank.tga bgcolor=0 0 0 255 value_w=0 value_texture=blank.tga value_color=100 100 100 100` |  |
| `menu_row_icon` | R | group | `id= posref=TL TL sizeref=w posparent=parent x=0 y=0 w=24 h=18 icon_id=icon icon_x=0 icon_y=-1 icon_color=255 255 255 255 icon_texture=blank.tga` |  |

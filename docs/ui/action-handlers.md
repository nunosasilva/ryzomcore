# Action handlers and procedures

What an interface event can run. Read [README.md](README.md) first.

## How they are called

- XML: `onclick_l="set"` with `params_l="dblink=UI:X|value=1"`, or in one attribute `onclick_l="set:dblink=UI:X|value=1"`. When both forms are given, a non-empty `params_l` wins.
- Parameters: `name=value|name=value`. The names are not case sensitive, the spaces around a value are removed. A value cannot hold a `|`.
- Lua: `runAH(elem, "set", "dblink=UI:X|value=1")`; the caller is a ctrl, a group or `nil`.
- An unknown handler only logs `not found action handler`.

## Procedures

A named list of actions, run by the handler `proc`:

```xml
<proc id="my_proc">
	<action handler="set" params="dblink=UI:VARIABLES:MY_VALUE|value=@0" />
	<action handler="lua" params="myWindow:refresh('@1')" cond="ne(@UI:VARIABLES:MY_VALUE,0)" />
</proc>
```

`onclick_l="proc" params_l="my_proc|5|abc"`: `@0` is the first argument after the name, `@1` the second. `cond` is an [expression](expressions.md); the action is skipped when it is false. An `@` that no digit follows is a normal database path.

## The ones used to build a window

| Handler | Parameters | Effect |
|---|---|---|
| `lua` | Lua code | Runs it. The code gets the element that called with `getUICaller()`. |
| `proc` | `name\|arg0\|arg1` | Runs a procedure. |
| `set` | `dblink`, `target_property`, `target`, `value` | Evaluates `value`, then writes it in the database (`dblink`) or in a property (`target_property=ui:interface:win:content:text:x`). `target` is an expression that gives the property. Never `SERVER:` nor `LOCAL:` (except `LOCAL:R2`): it stops a debug client. |
| `show`, `hide`, `show_hide` | id of a container, without a name | `show` also brings it to the front. `show_hide` with `profile\|pname=Name\|ptype=1` opens the [profile](profile-window.md) of a player. |
| `set_active` | `target`, `active` | Shows or hides any element. |
| `set_open` | `target`, `open` | Folds or unfolds a container. |
| `show_one` | `list`, `show` | Hides the elements of `list` (commas), shows `show`. |
| `hide_close` | `hide`, `close` | Hides, folds lists of elements. |
| `enter_modal` | `group` | Opens a modal; closes the other ones. |
| `push_modal` | `group` | Opens a modal over the current one. |
| `leave_modal` | | Closes the modal at the front. |
| `active_menu` | `menu`, `pushmodal`, `popmodal` | Opens a menu. |
| `copy` | `dbsrc`, `dbdst` | Copies a database branch. |
| `reset_variables` | `entry` | |
| `command` | text of a client command | Runs it. |
| `tab_select`, `ic_open`, `ic_close`, `ic_lock`... | | Internal, set by the elements. |

## All the handlers

By source file. The parameters are the names passed to `getParam` in the class, found by a script: one built by a parent function may be missing, and a handler without any may take a raw text. *Uses* counts the calls found in `interfaces_v3` (a text search: calls built at runtime are not counted).

### action_handler.cpp

| Handler | Parameters | Uses |
|---|---|---|
| `cancel_choose_ui_alpha` |  | 3 |
| `choose_ui_alpha` |  | 1 |
| `copy` | `dbdst`, `dbsrc` | 114 |
| `copy_to_clipboard` | raw text | 3 |
| `lock_unlock` |  | 2 |
| `reset_variables` | `entry` | 10 |
| `resize_w` | `elt`, `value`, `limit` |  |
| `set` | `dblink`, `target_property`, `target`, `value` | 3463 |
| `set_alpha` | `target`, `alpha` | 5 |
| `set_transparent` | raw text | 3 |
| `unlock_all_container` |  | 1 |
| `use_global_alpha_settings` |  | 1 |

### dbgroup_combo_box.cpp

| Handler | Parameters | Uses |
|---|---|---|
| `combo_box_select_end` | raw text |  |
| `combo_box_select_start` |  |  |

### dbgroup_select_number.cpp

| Handler | Parameters | Uses |
|---|---|---|
| `sn_down` |  |  |
| `sn_up` |  |  |

### group_container.cpp

| Handler | Parameters | Uses |
|---|---|---|
| `ic_close` |  |  |
| `ic_deactive` |  |  |
| `ic_help` |  | 2 |
| `ic_lock` |  |  |
| `ic_open` |  |  |
| `ic_popin` |  |  |
| `ic_popup` |  |  |

### group_editbox.cpp

| Handler | Parameters | Uses |
|---|---|---|
| `editbox_copy` |  |  |
| `editbox_cut` |  |  |
| `editbox_paste` |  |  |
| `editbox_select_all` |  |  |

### group_scrolltext.cpp

| Handler | Parameters | Uses |
|---|---|---|
| `gst_add` |  |  |
| `gst_newest` |  |  |
| `gst_sub` |  |  |
| `gst_unread` |  |  |

### group_tab.cpp

| Handler | Parameters | Uses |
|---|---|---|
| `tab_select` |  |  |

### group_tree.cpp

| Handler | Parameters | Uses |
|---|---|---|
| `tree_reset` | raw text | 1 |

### camera_recorder.cpp

| Handler | Parameters | Uses |
|---|---|---|
| `camera_recorder_playback` |  | 8 |
| `save_camera_record` |  | 8 |
| `toggle_camera_recorder` |  | 8 |

### client_chat_manager.cpp

| Handler | Parameters | Uses |
|---|---|---|
| `enter_talk` | `mode`, `channel` | 26 |
| `enter_tell` | `player` | 3 |
| `swap_chat_mode` | `update_capture` | 1 |
| `talk` | `mode`, `text`, `channel` | 27 |
| `talk_message` | raw text |  |
| `tell` | `player`, `text` | 2 |

### connection.cpp

| Handler | Parameters | Uses |
|---|---|---|
| `ask_create_char` | `name`, `charsum`, `slot`, `caracs`, `loc` | 5 |
| `ask_delete_char` | `slot` | 2 |
| `ask_valid_name` | `target`, `dblink` | 2 |
| `close_ring_session` | `slot` | 1 |
| `debug_outgame_reload_ui` |  | 2 |
| `debug_outgame_ui` |  | 2 |
| `disp_info` | `str`, `val` | 6 |
| `export_char` | `slot` |  |
| `get_slot` | `prop`, `target`, `slot` | 13 |
| `hide_chars_filters` |  | 1 |
| `import_char` |  |  |
| `import_char_init` |  |  |
| `import_char_reset` |  |  |
| `import_char_select` | raw text |  |
| `init_keyset_list` |  | 1 |
| `init_mainland_list` |  | 2 |
| `init_scenario_control` |  | 1 |
| `keyset_select` | raw text | 1 |
| `launch_game` | `edit_mode`, `slot` | 3 |
| `load_scenario` |  | 2 |
| `mainland_select` | raw text | 1 |
| `net_init_char_sel` | `slottexts` | 1 |
| `on_reload_test_page` |  | 1 |
| `open_ring_sessions` |  | 2 |
| `play_music_outgame` | `name`, `async` | 11 |
| `play_sound` | `name` | 229 |
| `repeatuntil` | `proc`, `cond` | 3 |
| `reset_keyset_list` |  | 1 |
| `reset_mainland_list` |  | 1 |
| `reset_pushed` | `dblink` | 29 |
| `scenario_information` | `ScenarioName` | 2 |
| `set_db_from_slot` | `dblink`, `slot` | 4 |

### entity_cl.cpp

| Handler | Parameters | Uses |
|---|---|---|
| `update_entities_color` |  | 1 |

### action_handler_base.cpp

| Handler | Parameters | Uses |
|---|---|---|
| `active_menu` | `menu`, `pushmodal`, `popmodal` | 119 |
| `convert_server_entities` | `dest`, `entity` | 1 |
| `milko_menu_do_reset_interface` | `mode` | 1 |
| `milko_menu_reset_interface` |  | 1 |
| `reset_camera` | `target` | 15 |
| `reset_interface` |  | 2 |
| `reset_keyboard_focus` |  | 9 |
| `reset_virtual_desktop` | `vdesk` | 4 |
| `set_edit_box_command` | `value`, `execute` |  |
| `set_keyboard_focus` | `target`, `select_all` | 17 |
| `set_server_id` | `value`, `target`, `remove_title` | 1 |
| `set_server_string` | `value`, `target` | 3 |
| `set_virtual_desktop` | `vdesk` | 7 |

### action_handler_debug.cpp

| Handler | Parameters | Uses |
|---|---|---|
| `ark_pacs_borders` | `on`, `off` |  |
| `debug_clusters` |  | 8 |
| `display_infos` |  | 7 |
| `memory_report` |  | 9 |
| `pacs_borders` |  | 8 |
| `primitive_down` |  | 8 |
| `primitive_up` |  | 8 |
| `profile` |  | 7 |
| `profile_fillrate` |  | 8 |
| `profile_texture` |  | 8 |
| `profile_vblock` |  | 8 |
| `real_weather` |  |  |
| `reload_landscape_ig` |  | 8 |
| `reload_season` |  | 8 |
| `render_mode` |  | 7 |
| `replay_movie` |  | 10 |
| `save_movie` |  | 10 |
| `switch_console_display` |  | 8 |
| `test` |  | 8 |
| `toggle_3d_filter` | raw text | 80 |
| `toggle_fly` |  | 8 |
| `toggle_freeze_graph` |  | 8 |
| `toggle_movie_recorder` |  | 9 |
| `toggle_primitive` |  | 8 |
| `toggle_render` |  | 7 |
| `toggle_season` |  | 8 |
| `toggle_weather_function` |  | 8 |
| `update_clouds` |  | 8 |
| `wind_test` |  | 8 |

### action_handler_edit.cpp

| Handler | Parameters | Uses |
|---|---|---|
| `edit_back` |  | 11 |
| `edit_copy` |  | 19 |
| `edit_cut` |  | 11 |
| `edit_delete_char` |  | 11 |
| `edit_expand` |  | 9 |
| `edit_expand_or_cycle_tell` |  | 8 |
| `edit_goto_block_begin` |  | 11 |
| `edit_goto_block_end` |  | 11 |
| `edit_goto_line_begin` |  | 11 |
| `edit_goto_line_end` |  | 11 |
| `edit_next_char` |  | 11 |
| `edit_next_line` |  | 11 |
| `edit_next_word` |  | 11 |
| `edit_paste` |  | 19 |
| `edit_previous_char` |  | 11 |
| `edit_previous_line` |  | 11 |
| `edit_previous_word` |  | 11 |
| `edit_select_all` |  | 11 |
| `edit_select_next_char` |  | 11 |
| `edit_select_next_word` |  | 11 |
| `edit_select_previous_char` |  | 11 |
| `edit_select_previous_word` |  | 11 |
| `edit_select_to_block_begin` |  | 11 |
| `edit_select_to_block_end` |  | 11 |
| `edit_select_to_line_begin` |  | 11 |
| `edit_select_to_line_end` |  | 11 |

### action_handler_game.cpp

| Handler | Parameters | Uses |
|---|---|---|
| `accept_duel_invitation` |  | 1 |
| `accept_guild_invitation` |  | 1 |
| `accept_pvp_challenge_invitation` |  | 1 |
| `accept_team_invitation` |  |  |
| `active_game_context_menu` |  |  |
| `add_shape` | `shape`, `skeleton`, `text`, `url`, `texture`, `highlight`, `transparency`, `x`, `y`, `z`, `scale`, `angle` | 2 |
| `animal_menu_option` |  | 2 |
| `animal_open_inventory` | raw text | 1 |
| `animal_target` | raw text | 1 |
| `assist` | `entity` | 2 |
| `assist_target` |  | 4 |
| `beast_order` | `order`, `beast_index` | 27 |
| `build_totem` |  | 2 |
| `close_all_labos_but` | raw text | 1 |
| `close_free_trial_game_quitting` |  | 2 |
| `configure_quit_dialog_box` |  | 1 |
| `context_add_to_friend_list` |  | 2 |
| `context_attack` |  | 3 |
| `context_buy_rm` |  | 2 |
| `context_cancel_zc_charge` |  | 2 |
| `context_choose_building` |  | 2 |
| `context_choose_mission` |  | 2 |
| `context_choose_zc_charge` |  | 2 |
| `context_create_guild` |  | 2 |
| `context_destroy_building` |  | 2 |
| `context_disengage` |  | 3 |
| `context_duel` |  | 2 |
| `context_exchange` |  | 2 |
| `context_extract_rm` |  | 5 |
| `context_free_look` |  | 2 |
| `context_guild_invit` |  | 2 |
| `context_invit` |  | 3 |
| `context_loot` |  | 2 |
| `context_mount` |  |  |
| `context_move` |  | 3 |
| `context_pvp_challenge` |  | 2 |
| `context_quartering` |  | 2 |
| `context_quit_guild` |  | 1 |
| `context_quit_team` | raw text | 5 |
| `context_ring_sessions` |  | 1 |
| `context_stop` |  | 3 |
| `context_talk` |  | 6 |
| `context_trade_cosmetic` |  | 2 |
| `context_trade_faction` |  | 2 |
| `context_trade_guild_options` |  | 2 |
| `context_trade_guild_role_master` |  | 2 |
| `context_trade_item` |  | 2 |
| `context_trade_outpost_building` |  | 2 |
| `context_trade_pact` |  | 2 |
| `context_trade_phrase` |  | 2 |
| `context_trade_skill` |  |  |
| `context_trade_teleport` |  | 2 |
| `context_unduel` |  | 2 |
| `context_unpvp_challenge` |  | 2 |
| `context_unseat` |  |  |
| `context_upgrade_rm` |  | 2 |
| `context_web_page` |  | 2 |
| `copy_to_desktop` | raw text | 16 |
| `do_beast_free` | raw text |  |
| `do_cancel_zc_charge` |  |  |
| `do_destroy_building` |  |  |
| `do_quit_guild` |  |  |
| `dodge` |  | 1 |
| `emote` | `nb`, `behav`, `custom_phrase` | 7 |
| `enter_crzone` | raw text | 2 |
| `entity_flying_text` | `text`, `entity`, `color` | 3 |
| `exit_free_look` |  | 1 |
| `fame_set_neutral` | `force`, `type` | 4 |
| `fullmap` |  | 4 |
| `game_config_apply` |  | 1 |
| `game_config_cancel` |  | 2 |
| `game_config_change_anisotropic` |  | 1 |
| `game_config_change_connection` |  | 2 |
| `game_config_change_emoji_mode` |  | 1 |
| `game_config_change_language` |  | 1 |
| `game_config_change_screen_ratio_custom` |  | 2 |
| `game_config_change_screen_ratio_mode` |  | 1 |
| `game_config_change_sound_driver` |  | 1 |
| `game_config_change_texture_mode` |  | 1 |
| `game_config_change_vid_freq` |  | 1 |
| `game_config_change_vid_fullscreen` |  | 1 |
| `game_config_change_vid_mode` |  | 1 |
| `game_config_change_vr_device` |  | 1 |
| `game_config_change_vr_enable` |  | 1 |
| `game_config_init` |  | 1 |
| `get_tt_bulk` | `dbbranch`, `dbstart`, `dbcount`, `dbmax` | 2 |
| `group_mission_abandon` | raw text |  |
| `group_mission_abandon_confirmed` | raw text |  |
| `group_mission_wake` | raw text |  |
| `launch_bug_report` |  |  |
| `launch_help` | `url`, `help_container` | 33 |
| `mission_abandon` | raw text | 1 |
| `mission_abandon_confirmed` | raw text |  |
| `mission_choose_next_valid` |  | 2 |
| `mission_option` | `id` | 16 |
| `mission_ring` | `id` | 8 |
| `mission_wake` | raw text | 1 |
| `navigate_outgame` | raw text |  |
| `no_target` |  | 6 |
| `open_mission_option` | `id` |  |
| `parry` |  | 1 |
| `paying_account` |  | 1 |
| `play_event_music` | `loop`, `xfade`, `music` | 4 |
| `player_tt_focus` |  | 1 |
| `player_tt_life` |  |  |
| `player_tt_sap` |  | 1 |
| `player_tt_stamina` |  | 1 |
| `quit_game` |  | 1 |
| `quit_ryzom` |  | 6 |
| `quit_ryzom_abort` |  | 1 |
| `quit_ryzom_now` |  | 3 |
| `refuse_duel_invitation` |  | 3 |
| `refuse_guild_invitation` |  | 2 |
| `refuse_pvp_challenge_invitation` |  | 1 |
| `refuse_team_invitation` |  |  |
| `remove_shapes` |  | 3 |
| `reselect_character` | `limbo` | 2 |
| `return_to_mainland` |  | 1 |
| `select_item` |  |  |
| `select_protected_slot` | raw text | 7 |
| `self_target` |  | 10 |
| `set_desktop` | raw text | 12 |
| `set_force_region_level` | `slot`, `targetRegion`, `targetLevel` |  |
| `set_mouse_scale` | `scale` | 1 |
| `set_price_in_db` | `ls`, `ms`, `bs`, `vbs`, `value` |  |
| `set_target_name` | `slot`, `target`, `title` | 2 |
| `set_ui_scale` | `scale` | 1 |
| `sort_tribefame` |  | 1 |
| `stop_event_music` | `xfade`, `music` | 1 |
| `target` | `entity`, `prefer_complete_match`, `quiet` | 12 |
| `target_landmark` | `search` | 1 |
| `target_teammate_shortcut` | `indexInTeam` | 32 |
| `toggle_chat` |  | 8 |
| `toggle_combat` |  | 7 |
| `toggle_free_look` |  | 2 |
| `toggle_help` |  | 8 |
| `trigger_show_icon_buffs` |  | 1 |
| `update_current_mode` | `value`, `dblink` |  |

### action_handler_help.cpp

| Handler | Parameters | Uses |
|---|---|---|
| `animal_dead_popup_tooltip` |  | 1 |
| `aura_modifier_tooltip` |  | 2 |
| `browse` | `name`, `url`, `show`, `localize` | 11 |
| `browse_faq` |  | 3 |
| `browse_redo` | `name` | 9 |
| `browse_refresh` | `name` | 3 |
| `browse_undo` | `name` | 9 |
| `close_help` |  | 8 |
| `help_keep` | raw text | 2 |
| `help_reset_pos` | `y` | 1 |
| `html_submit_form` | `name`, `button` |  |
| `item_botchat_mp_change_item_part` | `wnd`, `dbitem`, `prefix` | 1 |
| `item_help_mp_change_item_part` | raw text | 1 |
| `milko_kick` |  | 1 |
| `mk_inc_mode` |  | 2 |
| `on_close_help` | raw text | 1 |
| `open_help_auto` |  | 56 |
| `open_item_help` | `force_keep`, `prefer_new`, `chat_link_id` | 10 |
| `open_pact_help` |  |  |
| `open_phraseid_help` |  | 2 |
| `open_sbrick_help` | `force_keep`, `test_aura_disabled` | 9 |
| `open_skill_to_trade_help` |  |  |
| `open_title_help` | `from` | 5 |
| `send_stat_report` |  | 3 |
| `userpa_name_tooltip` | raw text | 1 |

### action_handler_item.cpp

| Handler | Parameters | Uses |
|---|---|---|
| `accept_exchange` | `counter` | 1 |
| `accept_exchange_invitation` |  | 1 |
| `can_drop_to_exchange` | `src` | 11 |
| `clear_selected_sheet` |  |  |
| `decline_exchange_invitation` |  | 1 |
| `destroy_item` | `quantity` | 2 |
| `drag_n_drop` | `src`, `dst`, `ah` |  |
| `drop_item` | `quantity` | 2 |
| `end_exchange` |  | 3 |
| `end_harvest` | raw text | 2 |
| `harvest_item` |  | 1 |
| `invalidate_exchange` | `counter` | 1 |
| `isitem` | `src` | 2 |
| `isitem_slot` | `src`, `test_empty` | 2 |
| `isplayeritem` |  |  |
| `item_consume` |  | 2 |
| `item_cristal_enchant` | raw text | 2 |
| `item_cristal_reload` |  | 2 |
| `item_execute` |  | 2 |
| `item_group_create` | `name` | 2 |
| `item_group_delete` | `name` | 1 |
| `item_group_equip` | `name` | 1 |
| `item_group_move` | `destination`, `name` |  |
| `item_menu_base_check` |  | 2 |
| `item_menu_check` |  | 2 |
| `item_menu_deactivate` |  | 1 |
| `item_text_display` | raw text | 2 |
| `item_text_edition` | raw text | 1 |
| `itemtoemptyslottest` | `src` | 1 |
| `link_item_in_chat` | `destination` | 15 |
| `move_item` | `to`, `nblist`, `listsheet`, `chest2A`, `chest2B`, `listsheet1`, `listsheet2` | 6 |
| `on_close_edit_custom` |  | 1 |
| `put_bag_item_to_exchange` |  | 1 |
| `put_exchange_item_to_bag` |  | 11 |
| `ring_xp_catalyser_stop_use` |  |  |
| `stack_item` |  | 1 |
| `swap_item` | `src` | 2 |
| `teleport_use` |  | 2 |
| `use_hotbar_item` | `slot` | 20 |
| `validate_edit_custom` |  | 1 |
| `validate_seed_sel` | `quantity` | 3 |
| `xp_catalyser_stop_use` |  |  |
| `xp_catalyser_use` |  | 2 |

### action_handler_misc.cpp

| Handler | Parameters | Uses |
|---|---|---|
| `add_link` | `expr`, `target`, `id`, `action`, `params`, `cond` | 26 |
| `anim_start` | `anim` | 239 |
| `anim_stop` | `anim` | 4 |
| `cancel_can_deactivate` |  |  |
| `command` | raw text | 64 |
| `confirm_can_deactivate` |  |  |
| `cycle_tell` |  | 7 |
| `editbox_number` | `value`, `max_value`, `min_value`, `update_text` | 9 |
| `enter_modal` | `group` | 88 |
| `eval_expr` | `expr` | 1 |
| `hide_close` | `hide`, `close` |  |
| `leave_modal` |  | 102 |
| `proc` | raw text | 977 |
| `push_modal` | `group` |  |
| `remove_link` | `id` | 23 |
| `reply_teller` |  | 8 |
| `reply_teller_once` |  | 8 |
| `screen_shot` |  | 8 |
| `screen_shot_jpg` |  | 8 |
| `screen_shot_png` |  | 8 |
| `set_active` | `active`, `target` | 1 |
| `set_open` | `open`, `target` | 16 |
| `show_one` | `list`, `show` |  |

### action_handler_move.cpp

| Handler | Parameters | Uses |
|---|---|---|
| `backward` |  | 8 |
| `camera_down` |  | 8 |
| `camera_turn_center` |  | 8 |
| `camera_turn_left` |  | 8 |
| `camera_turn_right` |  | 8 |
| `camera_up` |  | 8 |
| `change_compass_mode` |  | 8 |
| `force_camera_fp` |  |  |
| `force_run` |  |  |
| `force_sit` |  | 1 |
| `force_stand` |  |  |
| `force_walk` |  |  |
| `forward` |  | 8 |
| `free_mouse` |  | 8 |
| `front_selection` | raw text | 8 |
| `rear_view` | raw text | 8 |
| `run_action` | raw text | 1 |
| `set_pos` |  | 8 |
| `stop_action` | raw text |  |
| `strafe_left` |  | 8 |
| `strafe_right` |  | 8 |
| `toggle_auto_walk` |  | 8 |
| `toggle_camera` |  | 8 |
| `toggle_dodge_parry` |  | 7 |
| `toggle_light` |  | 8 |
| `toggle_names` | raw text | 7 |
| `toggle_run_walk` |  | 11 |
| `toggle_sit_stand` |  | 11 |
| `turn_left` |  | 8 |
| `turn_right` |  | 8 |

### action_handler_outpost.cpp

| Handler | Parameters | Uses |
|---|---|---|
| `outpost_ban_guild` | raw text | 2 |
| `outpost_ban_player` | raw text | 2 |
| `outpost_cancel_giveup` |  |  |
| `outpost_declare_war_start` |  |  |
| `outpost_declare_war_validate` |  |  |
| `outpost_do_ban_guild` |  |  |
| `outpost_do_ban_player` |  |  |
| `outpost_do_giveup` | raw text |  |
| `outpost_giveup` | raw text | 1 |
| `outpost_init_squad_map` | raw text | 1 |
| `outpost_insert_squad` | raw text | 1 |
| `outpost_pvp_join` | raw text |  |
| `outpost_remove_squad` |  | 1 |
| `outpost_select_att_period` | raw text | 24 |
| `outpost_select_def_period` | raw text | 24 |
| `outpost_select_from_bc` |  | 1 |
| `outpost_select_squad_capital` | raw text | 1 |
| `outpost_set_squad` | `line` | 1 |
| `outpost_squad_map_send` | raw text | 1 |
| `outpost_unselect` |  | 1 |
| `outpost_update_time_zone_auto` |  |  |

### action_handler_phrase.cpp

| Handler | Parameters | Uses |
|---|---|---|
| `can_memorize_phrase_or_macro` | `src` | 2 |
| `cast_macro` |  |  |
| `cast_phrase` |  |  |
| `cast_phrase_or_create_new` | raw text | 2 |
| `chat_link_phrase_copy_check` |  | 1 |
| `copy_linked_phrase` |  | 1 |
| `delete_phrase_or_forget_macro` | raw text | 2 |
| `do_delete_phrase_or_forget_macro` | `isMain`, `memoryIndex`, `isMacro`, `phraseId` |  |
| `forget_phrase_or_macro` |  |  |
| `link_phrase_in_chat` | `destination` | 3 |
| `memorize_phrase_or_macro` | `src` | 3 |
| `phrase_book_skill_filter` | `bt` | 1 |
| `phrase_can_drag_castable` |  | 2 |
| `phrase_cancel_cast` |  | 6 |
| `phrase_cancel_cast_next` |  | 1 |
| `phrase_change_name` |  | 1 |
| `phrase_check_can_cristalize` |  | 2 |
| `phrase_combat_restrict_tooltip` |  | 1 |
| `phrase_cristalize` |  | 1 |
| `phrase_edit` |  | 1 |
| `phrase_faber_select_plan` |  | 1 |
| `phrase_link_ctrl_rclick` |  | 1 |
| `phrase_link_stop` | raw text | 1 |
| `phrase_memory_before_menu` |  | 2 |
| `phrase_memory_copy` | `mode` | 2 |
| `phrase_new` |  | 1 |
| `phrase_select_icon` |  | 1 |
| `phrase_select_main_brick` | `index` | 1 |
| `phrase_select_memory` | `value` | 1 |
| `phrase_select_memory_2` | `value` | 1 |
| `phrase_select_new_brick` | `type` | 2 |
| `phrase_select_param_brick` | `index`, `param_index` | 1 |
| `phrase_set_icon` | `index` | 1 |
| `phrase_update_all_memory_ctrl_regen_tick_range` |  | 1 |
| `phrase_update_from_action_malus` |  | 1 |
| `phrase_update_from_hand` |  | 6 |
| `phrase_validate` |  | 1 |
| `phrase_validate_brick` |  | 2 |
| `phrase_validate_on_enter` |  | 1 |
| `run_shortcut` | raw text | 100 |
| `select_shortcut_bar` | raw text | 40 |
| `select_shortcut_bar_2` | raw text |  |

### action_handler_ui.cpp

| Handler | Parameters | Uses |
|---|---|---|
| `close` | raw text |  |
| `dock_undock_chat` | raw text | 3 |
| `exchange` |  |  |
| `hide` | raw text | 15 |
| `mount_unmount` |  | 4 |
| `open` | raw text |  |
| `open_close` | raw text |  |
| `popin` | raw text |  |
| `popup` | raw text |  |
| `popup_popin` | raw text |  |
| `set_top_window` | `win` | 1 |
| `show` | raw text | 23 |
| `show_hide` | `pname`, `ptype`, `web` | 233 |
| `show_on_press` | raw text |  |
| `talk_untalk` |  | 7 |

### action_phrase_faber.cpp

| Handler | Parameters | Uses |
|---|---|---|
| `phrase_faber_on_close` |  | 1 |
| `phrase_faber_select_mp` | `item_req` | 1 |
| `phrase_faber_select_mp_quantity` |  | 4 |
| `phrase_faber_validate` |  | 1 |
| `phrase_faber_validate_mp` |  | 1 |
| `phrase_faber_validate_on_enter` |  | 1 |

### bar_manager.cpp

| Handler | Parameters | Uses |
|---|---|---|
| `bar_manager_on_animal` | raw text | 1 |
| `bar_manager_on_target` |  | 1 |
| `bar_manager_on_team` | raw text | 1 |
| `bar_manager_on_user_scores` |  | 4 |

### bot_chat_manager.cpp

| Handler | Parameters | Uses |
|---|---|---|
| `close_bot_chat_program` |  | 4 |

### bot_chat_page_create_guild.cpp

| Handler | Parameters | Uses |
|---|---|---|
| `enter_guild_creation` | `guild`, `icon`, `desc` | 1 |

### bot_chat_page_dynamic_mission.cpp

| Handler | Parameters | Uses |
|---|---|---|
| `accept_dm` |  | 1 |
| `change_dm_option` | `id` | 3 |
| `regen_dm` |  | 1 |

### bot_chat_page_mission.cpp

| Handler | Parameters | Uses |
|---|---|---|
| `accept_mission` |  | 1 |
| `select_mission` |  | 1 |

### bot_chat_page_player_gift.cpp

| Handler | Parameters | Uses |
|---|---|---|
| `valid_player_gift` |  | 1 |

### bot_chat_page_trade.cpp

| Handler | Parameters | Uses |
|---|---|---|
| `botchat_confirm_destroy` |  | 2 |
| `botchat_enter_destroy` |  | 1 |
| `botchat_refill_item_type_choice_list` | `dest`, `src`, `offset` | 2 |
| `botchat_refresh_resale` |  | 1 |
| `botchat_tt_item_type` |  | 3 |
| `buy_item` |  | 1 |
| `cancel_trade` |  | 1 |
| `change_botchat_buy_filter_give_focus_to_max` |  | 1 |
| `change_resale_margin` | raw text | 4 |
| `confirm_change_botchat_buy_filter` |  | 3 |
| `confirm_change_botchat_buy_filter_class` |  | 2 |
| `confirm_change_botchat_buy_filter_item_type` |  | 2 |
| `confirm_change_botchat_buy_filter_mp` | raw text | 1 |
| `confirm_trade` | `resale`, `noconfirm` | 5 |
| `enter_change_botchat_buy_filter` | `dbext`, `title`, `maxvalue` | 1 |
| `enter_change_botchat_buy_filter_class` |  | 1 |
| `enter_change_botchat_buy_filter_item_type` |  | 2 |
| `enter_change_botchat_buy_filter_mp` |  | 1 |
| `reset_botchat_buy_filter` |  | 1 |
| `reset_botchat_buy_filter_class` |  | 1 |
| `sell_item` |  | 1 |

### chat_link_ui.cpp

| Handler | Parameters | Uses |
|---|---|---|
| `chat_attachment_tooltip` |  |  |
| `chat_link_tell` | raw text | 3 |
| `chat_position_on_map` | raw text | 2 |
| `close_chat_position` | raw text | 2 |
| `open_chat_attachment` |  |  |
| `share_map_position` | `source`, `destination` | 9 |

### chat_text_manager.cpp

| Handler | Parameters | Uses |
|---|---|---|
| `chat_add_friend` |  | 1 |
| `chat_mention` | raw text | 8 |
| `chat_react` |  | 1 |
| `chat_reaction` | raw text |  |
| `chat_titled_url` | raw text |  |
| `chat_url` | raw text |  |
| `copy_chat` |  | 1 |
| `copy_chat_popup` | raw text |  |
| `copy_chat_sheet_id` |  | 1 |
| `quote_chat` | raw text | 2 |

### chat_window.cpp

| Handler | Parameters | Uses |
|---|---|---|
| `add_teller_to_friend_list` |  | 1 |
| `add_teller_to_ignore_list` | `id` |  |
| `chat_box_entry` |  | 17 |
| `invite_to_ring_session` |  | 1 |
| `update_free_teller_headers` |  |  |

### dbgroup_list_sheet.cpp

| Handler | Parameters | Uses |
|---|---|---|
| `list_sheet_add_row` |  |  |
| `list_sheet_change_start_item` | `index` | 2 |
| `list_sheet_sub_row` |  |  |

### dbgroup_list_sheet_text.cpp

| Handler | Parameters | Uses |
|---|---|---|
| `list_sheet_text_change_start_item` | `index` | 2 |
| `list_sheet_text_reset_selection` | raw text | 1 |
| `lst_rclick` | raw text |  |
| `lst_select` | raw text |  |

### dbgroup_list_sheet_text_share.cpp

| Handler | Parameters | Uses |
|---|---|---|
| `team_share_choose` |  | 1 |
| `team_share_valid` |  | 1 |

### emoji_picker.cpp

| Handler | Parameters | Uses |
|---|---|---|
| `emoji_pick` | `name` |  |
| `emoji_picker_filter` |  | 1 |
| `emoji_picker_open` | `field` | 2 |
| `emoji_picker_opened` |  | 1 |
| `emoji_picker_tab` | `group` |  |

### encyclopedia_manager.cpp

| Handler | Parameters | Uses |
|---|---|---|
| `ency_click_album` | raw text |  |
| `ency_click_thema` | raw text |  |

### group_compas.cpp

| Handler | Parameters | Uses |
|---|---|---|
| `set_compas` | `compass`, `menu`, `id` |  |
| `set_compass_north` | `compass` | 2 |
| `set_team_compas` | `compass` | 1 |

### group_html_webig.cpp

| Handler | Parameters | Uses |
|---|---|---|
| `browse_home` | `name` | 9 |

### group_in_scene_bubble.cpp

| Handler | Parameters | Uses |
|---|---|---|
| `bubble_next` |  | 3 |
| `bubble_skip` |  | 3 |
| `character_bubble` | `entity`, `text`, `time` |  |
| `context_help` | `target`, `text`, `itext` |  |
| `context_help_html` | raw text | 5 |
| `context_help_ignore` |  |  |
| `dynchat_click_option` | raw text | 1 |
| `message_popup` | `text0`, `text1`, `time` |  |
| `skill_popup` | `skillid`, `delta`, `time` |  |

### group_in_scene_user_info.cpp

| Handler | Parameters | Uses |
|---|---|---|
| `reset_character_in_scene` | raw text | 2 |

### group_map.cpp

| Handler | Parameters | Uses |
|---|---|---|
| `create_user_landmark` | raw text | 1 |
| `create_user_landmark_at_user_pos` | raw text | 1 |
| `land_mark_filter` | `map`, `text`, `group` | 2 |
| `land_mark_result_selected` | `map`, `index` | 1 |
| `land_mark_selected` |  | 1 |
| `land_mark_teleport` |  | 1 |
| `map_back` | `map` | 1 |
| `map_center` | `map` | 4 |
| `map_landmark_by_index` | `map`, `type`, `menu`, `index` |  |
| `map_teleport` |  | 2 |
| `map_zoom_in` | `map` | 3 |
| `map_zoom_out` | `map` | 3 |
| `remove_user_landmark` |  | 1 |
| `rename_user_landmark` |  | 1 |
| `respawn_map_valid` | `map` | 1 |
| `update_landmarks_color` |  | 1 |
| `validate_user_landmark_name` |  | 2 |
| `world_map_right_click` | `map`, `menu` | 2 |

### group_quick_help.cpp

| Handler | Parameters | Uses |
|---|---|---|
| `run_quick_help` | raw text |  |
| `submit_quick_help` | raw text |  |

### guild_manager.cpp

| Handler | Parameters | Uses |
|---|---|---|
| `ascensor_teleport` |  | 1 |
| `guild_inv_get_money` |  | 2 |
| `guild_inv_put_money` |  | 2 |
| `guild_member_chg_to_bearer` |  | 1 |
| `guild_member_chg_to_high_officer` |  | 1 |
| `guild_member_chg_to_leader` |  | 1 |
| `guild_member_chg_to_member` |  | 1 |
| `guild_member_chg_to_officer` |  | 1 |
| `guild_member_chg_to_recruiter` |  | 1 |
| `guild_member_do_change_leader` |  |  |
| `guild_member_kick` |  | 1 |
| `guild_member_menu_open` |  | 1 |
| `guild_sheet_open` | `update_members` | 1 |
| `guild_tell_member` |  | 1 |
| `sort_guild_list` |  | 1 |

### interface_ddx.cpp

| Handler | Parameters | Uses |
|---|---|---|
| `ddx_bool_button` |  | 3 |
| `ddx_cancel` | raw text | 2 |
| `ddx_color` |  |  |
| `ddx_init` | raw text | 2 |
| `ddx_scroll` | raw text | 2 |
| `ddx_scroll_end` | raw text | 2 |
| `ddx_update` | raw text | 1 |

### interface_manager.cpp

| Handler | Parameters | Uses |
|---|---|---|
| `save_ui` |  | 2 |

### inventory_manager.cpp

| Handler | Parameters | Uses |
|---|---|---|
| `can_drop_to_hotbar` | `src` | 1 |
| `inv_auto_equip` |  | 1 |
| `inv_can_drag` |  | 2 |
| `inv_can_drop` | `src` | 7 |
| `inv_cannot_drop` |  | 6 |
| `inv_drag` | raw text | 8 |
| `inv_drop` | `src` | 10 |
| `inv_search_button` | raw text | 1 |
| `inv_search_unfocus` | raw text | 1 |
| `inv_set_search` |  | 2 |
| `inv_temp_all` |  | 3 |
| `inv_temp_none` |  | 1 |
| `inv_temp_to_bag` |  | 1 |
| `lock_inv_item` |  | 3 |

### lua_ihm_ryzom.cpp

| Handler | Parameters | Uses |
|---|---|---|
| `lua` | raw text | 773 |
| `script` | raw text |  |

### macrocmd_key.cpp

| Handler | Parameters | Uses |
|---|---|---|
| `ah_assign_key` |  | 1 |
| `editcmd_change_action` | raw text | 1 |
| `editcmd_change_category` | raw text | 1 |
| `editcmd_change_first_param` | raw text | 4 |
| `editcmd_change_second_param` | raw text | 2 |
| `editcmd_cmd_def_key` | raw text | 2 |
| `editcmd_ok` | raw text | 1 |
| `editcmd_open` | raw text | 1 |
| `keys_assign` |  | 2 |
| `keys_delete` |  | 1 |
| `keys_edit` |  | 1 |
| `keys_new` |  | 1 |
| `keys_open` |  | 1 |

### macrocmd_manager.cpp

| Handler | Parameters | Uses |
|---|---|---|
| `eb_update_macro_text` | raw text | 1 |
| `macro_icon_creation_ok` |  | 1 |
| `macro_icon_creation_open` |  | 1 |
| `macro_receive_action_end` |  | 1 |
| `macros_chat_link` | `destination` | 3 |
| `macros_copy` |  | 1 |
| `macros_del` |  | 1 |
| `macros_do_del` | `MacroId` |  |
| `macros_edit` |  | 1 |
| `macros_exec` |  | 1 |
| `macros_new_macro` |  | 1 |
| `macros_open` |  | 1 |
| `macros_unassign` |  | 1 |
| `new_macro_cmd_copy` |  | 1 |
| `new_macro_cmd_delete` |  | 1 |
| `new_macro_cmd_edit` |  | 1 |
| `new_macro_cmd_move_down` |  | 1 |
| `new_macro_cmd_move_up` |  | 1 |
| `new_macro_enter_name` |  | 1 |
| `new_macro_new_cmd` |  | 1 |
| `new_macro_ok` |  | 1 |
| `new_macro_open` |  | 1 |
| `set_macro_back` | `target`, `value` | 1 |
| `set_macro_icon` | `target`, `value` | 1 |
| `set_macro_over` | `target`, `value` | 1 |

### music_player.cpp

| Handler | Parameters | Uses |
|---|---|---|
| `music_player` | `volume`, `song` | 9 |

### people_interraction.cpp

| Handler | Parameters | Uses |
|---|---|---|
| `add_all_guild_members` |  | 2 |
| `add_all_team_members` |  | 1 |
| `add_contact` |  | 2 |
| `add_contact_begin` | `group` | 3 |
| `change_contact_group` |  | 2 |
| `change_contact_group_begin` | `group` | 1 |
| `chat_group_filter` | raw text | 5 |
| `chat_group_update_prompt` |  | 1 |
| `chat_source_selected` | raw text |  |
| `chat_target_selected` | raw text | 7 |
| `contact_direct_chat` |  | 2 |
| `dismiss_member` |  | 1 |
| `leave_team_chat` |  | 1 |
| `menu_tell_contact` |  | 2 |
| `move_contact` | `list` | 2 |
| `new_party_chat` |  |  |
| `new_user_chat` |  |  |
| `party_chat_invite` |  | 1 |
| `quit_team` |  | 2 |
| `remove_all_guild_members` |  | 2 |
| `remove_all_team_members` |  | 1 |
| `remove_contact` |  | 2 |
| `remove_party_chat` |  | 1 |
| `remove_user_chat` |  |  |
| `select_chat_source` |  | 3 |
| `select_chat_target` | `menu`, `party_chats` | 3 |
| `set_successor` |  | 1 |
| `set_team_leader` |  | 1 |
| `share_seeds` |  |  |
| `sort_contacts` |  | 1 |
| `sort_contacts_by_index` |  | 1 |
| `sort_contacts_by_name` |  | 1 |
| `sort_contacts_by_online` |  | 1 |
| `team_target` | raw text | 2 |
| `tell_contact` |  | 3 |
| `toggle_chat_eb_vis` |  | 1 |
| `user_chat_active` |  |  |
| `validate_party_chat_name` |  | 1 |

### people_list.cpp

| Handler | Parameters | Uses |
|---|---|---|
| `contact_entry` |  | 2 |

### player_trade.cpp

| Handler | Parameters | Uses |
|---|---|---|
| `exchange_left_click_on_slot` |  | 11 |
| `player_trade_start` |  | 1 |

### skill_manager.cpp

| Handler | Parameters | Uses |
|---|---|---|
| `title_combobox_button` |  | 1 |
| `title_combobox_changed` |  | 1 |
| `title_init_combobox` |  | 2 |

### sphrase_manager.cpp

| Handler | Parameters | Uses |
|---|---|---|
| `phrase_counter_update` | `cyclic` | 2 |
| `phrase_debug_client` |  | 1 |

### task_bar_manager.cpp

| Handler | Parameters | Uses |
|---|---|---|
| `gestion_windows_update_key_binding` |  | 1 |
| `taskbar_expand_on_off` |  |  |

### login.cpp

| Handler | Parameters | Uses |
|---|---|---|
| `accept_eula` |  | 1 |
| `close_patch` |  | 1 |
| `create_account_login` |  | 1 |
| `create_account_rules` | raw text | 5 |
| `debug_login_next_screen` |  | 1 |
| `debug_login_prev_screen` |  | 1 |
| `debug_login_reload_ui` |  | 1 |
| `debug_login_toggle_help` |  | 1 |
| `debug_login_ui` |  | 1 |
| `init_res_lod` |  | 1 |
| `less_lod` |  | 1 |
| `less_res` |  | 1 |
| `login_connect` |  | 2 |
| `login_connect_2` |  |  |
| `login_patch` |  | 1 |
| `login_quit` |  | 11 |
| `login_tab` |  | 1 |
| `more_lod` |  | 1 |
| `more_res` |  | 1 |
| `on_back_to_login` |  | 1 |
| `on_connect_to_shard` | `cookie`, `fsAddr` |  |
| `on_create_account` |  |  |
| `on_create_account_close` |  | 2 |
| `on_create_account_submit` |  | 1 |
| `on_game_configuration` |  | 1 |
| `on_login` |  | 4 |
| `on_scan_data_close` |  | 2 |
| `on_scan_data_start` |  | 1 |
| `open_url` | raw text | 9 |
| `reboot` |  | 1 |
| `set_release_note` | `shard`, `group` | 2 |
| `shard_select` |  | 1 |
| `uninit_res_lod` |  | 1 |

### main_loop.cpp

| Handler | Parameters | Uses |
|---|---|---|
| `debug_ui_ctrl` |  |  |
| `debug_ui_group` |  |  |
| `debug_ui_view` |  |  |
| `show_timed_fx` |  | 8 |

### main_loop_debug.cpp

| Handler | Parameters | Uses |
|---|---|---|
| `debug_ui_inspect_element_under_mouse` |  | 8 |
| `debug_ui_next_element_under_mouse` |  | 8 |
| `debug_ui_prev_element_under_mouse` |  | 8 |

### editor.cpp

| Handler | Parameters | Uses |
|---|---|---|
| `open_scenario_control` | `showHide` | 4 |
| `r2_stop_live` | `confirmStopLive` | 5 |
| `r2ed_anim_dm_mode` |  | 1 |
| `r2ed_anim_test_mode` |  |  |
| `r2ed_cancel_tool` |  | 8 |
| `r2ed_context_command` | `commandId` | 24 |
| `r2ed_context_menu` |  |  |
| `r2ed_create_entity` | `PaletteId` |  |
| `r2ed_dm_gift_begin` |  |  |
| `r2ed_dm_gift_validate` |  |  |
| `r2ed_freeze_unfreeze_botobjects` |  | 4 |
| `r2ed_go_test` |  | 2 |
| `r2ed_invite_character` |  | 2 |
| `r2ed_redo` |  | 5 |
| `r2ed_stop_test` |  | 7 |
| `r2ed_teleport` |  | 9 |
| `r2ed_try_go_test` |  | 5 |
| `r2ed_undo` |  | 5 |

### instance.cpp

| Handler | Parameters | Uses |
|---|---|---|
| `r2ed_delete_selected_instance` |  |  |
| `r2ed_dump_lua_table` | `depth` | 1 |
| `r2ed_move` |  | 1 |
| `r2ed_picker_lua` | `CursCanPickInstance`, `CursCannotPickInstance`, `CursCanPickPos`, `CursCannotPickPos`, `WantMouseUp`, `IgnoreInstances`, `TestFunc`, `PickFunc`, `PickPosFunc` | 8 |
| `r2ed_rotate` |  | 1 |
| `r2ed_select_instance` | raw text |  |

### tool_create_entity.cpp

| Handler | Parameters | Uses |
|---|---|---|
| `r2ed_toggle_draw_array` |  | 1 |

### tool_select_move.cpp

| Handler | Parameters | Uses |
|---|---|---|
| `r2ed_select_move` |  | 5 |

### tool_select_rotate.cpp

| Handler | Parameters | Uses |
|---|---|---|
| `r2ed_select_rotate` |  | 6 |

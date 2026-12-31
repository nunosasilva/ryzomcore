# Chat sharing, quotes, mentions and emoji

Players can put items, actions, positions, map locations, landmarks and macros into a chat message, quote an earlier message and mention players or groups. The receiving clients show these as links. The protocol lives in `ryzom/common/src/game_share/chat_message.h`.

## Message flow

1. The client keeps each inserted link as a text tag of the chat edit box (`CGroupEditBox::CTextTag`); the tag stores a serialized `CChatMessageReference`. On send, `CHAT_SHARE::buildRequest` (`ryzom/client/src/interface_v3/chat_link_ui.cpp`) turns text and tags into a `CChatMessageRequest`.
2. The client sends `STRING:CHAT_SHARE` with chat mode, dynamic channel, tell receiver and the request (`CClientChatManager::chat` / `tell`). The FS forwards it to the EGS as `CLIENT:STRING:CHAT_SHARE`.
3. The EGS (`cbClientChatShare`, `ryzom/server/src/entities_game_service/client_messages.cpp`) builds the message parts from server state: items from the inventory slot, actions from the known phrases or the phrase sheet, positions from the character or the requested map point. Macros are client data and are only checked against their limits. The resulting `CChatMessage` goes to the IOS as `CHAT_SHARE`.
4. The IOS (`cbChatShare`, `ryzom/server/src/input_output_service/messages.cpp`, and `CChatManager`) filters the text, resolves mentions, attaches the quote and sends the regular `CHAT` / `TELL` impulse. A `CChatMessageTrailer` is appended to that impulse; clients without support ignore the remaining bits. Item names are resolved per receiver before sending.
5. The sender gets `STRING:CHAT_SHARE_RESULT` with its request id. The edit box is only cleared once the server accepted the message.

A tell to a name that is not on the shard is not sent through the shard unifier. The IOS writes it to the chat log, with its links, quote or reaction, and the sender gets his own line back.

A tell without links goes the same way, without request id (`CClientChatManager::tellShared`): the client does not print the sender's own line, the IOS sends it back with the message id, so reactions show on it and the sender can react to and quote his own tell. Offline, for a banned client and on a server without `STRING:CHAT_SHARE` (the client's `msg.xml` is the server's) the client sends `STRING:TELL` and prints the line itself as before.

A tell the IOS drops without a word (muted sender or receiver, sender on the receiver's ignore list) still looks sent: the sender gets his own line, nobody else gets the tell, a reaction on it or a quote of it.

## Parts and references

| Part (`CChatMessagePart`) | Built from reference (`CChatMessageReference`) |
|---|---|
| `Text` | text between references |
| `Item` | `Item`: inventory slot |
| `Phrase` | `KnownPhrase`: known phrase index, `PhraseSheet`: rolemaster phrase sheet |
| `Position` | `Position`: own position, `MapPosition`: map location or user landmark |
| `Macro` | `Macro`: name, icon, display text and commands |
| `Reaction` | `Reaction`: reacted message id, emoji name, add or remove |
| `Revision` | none: only the chat bridge makes it (revised message id, deleted or edited) |

`Mention` references do not become parts: `@team`, `@guild` and `@all` stay in the text and are mapped to a `CChatMessageMention` with their scope.

Limits are in `CHAT_MESSAGE` (`chat_message.h`): 255 characters of text, 8 references per message, 32 commands per macro and 64 KiB of serialized data.

## Mentions

- `@name` mentions a player; the IOS resolves the name, also across shards.
- `@team` and `@guild` follow the client language (`uiTeam`, `uiGuild`) and only apply in the team or guild channel.
- `@all` is a command word in every language. It needs account privileges, like copying a sheet id, and does not apply in tells.

## Positions

- A `Position` carries the coordinates in millimetres, the place, region and continent names for the receiver, the sender and the time.
- `Continent` holds the continent's place name (for example `continent_fyros`), used for the localized display. Requests name the continent like the client maps (`fyros`), the EGS compares by the `CONTINENT` id.
- "Show on map" finds the continent from the coordinates, opens the most detailed map containing the point and shows a marker for 30 seconds. "Save as landmark" opens the normal landmark name dialog, so the landmark file is only written by the existing landmark code.

## Macros

A shared macro opens prefilled in the macro editor as a new macro. Commands the receiving client does not know are left out; the key shortcut is never shared. The macro is only saved when the player confirms the editor.

## Reactions

A reaction is a message of its own with a single `Reaction` part, sent to the channel of the reacted message ("React" in the chat line menu, or a click on an emoji of the reaction row). The IOS accepts it where a quote of the same message would be accepted and does not keep it in its message history. Player reactions are logged as `chat_reaction` lines; the bridge adds or removes the matching Zulip reaction, once per emoji with the bot account, and Zulip reactions come back through the IOS command `bridgeReaction`. Clients do not display it as a chat line: they add or remove the sender in the reaction row below the reacted message, whose emoji tooltip lists the players. Reactions to messages no longer shown, and reactions sent before the client received the message, are not kept. A Zulip reaction that arrives before the IOS has acknowledged the message to the bridge is dropped.

## Edits and deletions from Zulip

A message written in Zulip can be edited or deleted there afterwards; nothing can be edited or deleted in game. The bridge sends an edit with the IOS command `bridgeEdit <message_id> <target_lang|-> <text64>` (the new text first, then one call per translation of it) and a deletion with `bridgeDelete <message_id>`, both with the game id of the message. The IOS only accepts them for a message that came from the bridge and is still in its history. It sends a message of its own to the audience of the revised message, like a reaction: the new content followed by a single `Revision` part, or the `Revision` part alone for a deletion. Its history takes the new content (a later quote shows it) or forgets the deleted message (no quote, reaction or translation of it any more). Clients replace the line of that message in every window that shows it, with the marker `uiChatEdited` behind the text, or remove the line with its reactions; a line that is no longer in the window, the bubbles and the chat log file are left as they are. A client that does not know the `Revision` part shows the text of the impulse as a new line: the edited text, or `(message deleted)`.

Zulip sends the edit and deletion events of a channel message to the translation bot, a subscriber. For a direct message that involves a player the fork adds the bot admin to the receivers of these events (`ryzom_bridge/recipients.py`), like it does for the message itself and its reactions. The bot cannot read such a direct message again, so the fetcher keeps what it needs of each message for 24 hours (`Zulip-Msg-Info-<id>`) and takes the new text from the event. An edit or a deletion of a message the game never got, or got more than 24 hours ago, is not sent to the game.

## Language prefix

The IOS routes translations with a prefix it writes itself, `:xx:` or `>:xx:`, `xx` being a language code of the string manager (`wk`, `en`, `de`, `fr`, `ru`, `es`). A player cannot write one: `filterClientInput` removes the first colon of such a start. Only these codes count as a prefix (`isLanguagePrefix` in `chat_manager.cpp`), so a message can start with an emoji whose name has two characters, like `:+1:` or `:ok:`.

## Chat window

- Messages with links, quotes or group mentions leave the input when they are sent and come back if the server refuses them.
- Jump buttons to the newest message and to the first unread one (`button_newest`, `button_unread` of `CGroupScrollText`), with a line above the first message that arrived in an inactive tab.
- Emoji with a picker beside each chat input, and beside the text fields of the windows that ask for it (`emoji_button`, [ui/api.md](ui/api.md#emojis)); the emoji data and its tooling are described in `ryzom/tools/emoji/README.md`.

## Zulip bridge

The IOS logs shared messages with their parts (`chat_meta` lines), so `ryzom/server/tools/rytranszulip` can forward links and quotes to Zulip. `quote_bridge.py` validates quotes written in Zulip and renders game quotes there. An answer written in Zulip is never lost because of its quote: when the quote does not match its original (another server, another conversation, a changed text) the game gets the answer without the quote; when the bot cannot read the original (a direct message between two other users) the IOS checks the quote alone (`resolveQuote`: same channel, same participants of a tell); and when the IOS refuses the quote, for example because it restarted and lost its message history, `ios_dispatcher.py` sends the answer again without it (`Chat-External-NoQuote-<external id>`, so its translations name no quote either). A game message with a quote starts like every game message, with the player name (a translation with its language marker), followed by the quote block. A Zulip mention `@**Name**` in a channel message reaches the IOS as `@Name` and is resolved like a mention typed in game, as long as the text fits a game message (`CHAT_MESSAGE::MaxTextLength`); wildcard, silent and id-qualified mentions, mentions in code or links and direct messages are left as they are.

In a tell, a Zulip user is the character of the same name: `~Name` in game, `name@ig.ryzom.com` in Zulip. The bridge adds its shard to the receiver of a direct message (`tell:name(Shard)`), and the IOS gives the Zulip author's own character a copy of it as a line from the receiver. A reaction on a tell goes to the players who have that line and, when the tell passed the bridge, to Zulip, whoever is in game by then; a quote or reaction on a tell is only accepted from its two participants. A quote in a direct message from Zulip is accepted when the receiver or the author's own character is in game (`resolveQuote` looks the author up by name on the receiver's shard, like `bridgeChat`); with neither in game the IOS refuses it and the bridge sends the answer without the quote.

## Translation keys

The UI keys used by these features are maintained in the online translations, among them `uiChatLinkMenu*`, `uiChatLinkClipboard`, `uiChatLinkDoesNotFit`, `uiChatQuoteSourceChannelOnly`, `uiChatLocation`, `uiChatPositionShowOnMap`, `uiChatPositionSaveLandmark`, `uittChatJumpNewest`, `uittChatJumpUnread`, `uiChatReact`, `uiChatEdited` and `uiCopySheetId`.

## Credits

- Chat sharing, quotes, mentions and chat window: Xiao
- Emoji: Riasan

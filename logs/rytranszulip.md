# rytranszulip

## 2026-12-20 — Edits and deletions of Zulip messages reach the game

- An edited Zulip message is no longer sent to the game as a new message: the fetcher marks it (`chat["edit"]`, `chat["edit_of"]` = game id of the message) and the IOS dispatcher calls `bridgeEdit`, for the new text and for each translation of it. An edit of a message the game does not know is not sent to it.
- New: the `delete_message` event. The fetcher queues a deletion for a message the game got, the IOS dispatcher calls `bridgeDelete`.
- The same edit or deletion event can reach both Zulip accounts: only the first one is handled (`firstRevisionEvent`).
- The fetcher keeps sender, recipients and type of each message for 24 hours (`Zulip-Msg-Info-<id>`): the bot cannot read a direct message between two other users again, so its edit is built from that and from the text of the event.
- Needs the IOS commands `bridgeEdit` and `bridgeDelete` and, for direct messages, the Zulip fork that sends these events to the bot admin. See `docs/chat.md`.

## 2026-08-22 — 🐛 Retranslate edited Zulip messages, fix image links

- Added support for Zulip's `update_message` event: when a user edits a message, the fetcher now re-fetches its raw content and re-ingests it for translation (`ingestZulipMessage`), reusing the original message's stored source language (`Zulip-Msg-Lang-<id>` cache key) instead of mis-sourcing the language on re-translation. Edits made by the bot itself (i.e. the translation being appended) are ignored to avoid a translation loop, as are rendering-only edits.
- Registered the `update_message` event type alongside `message` in `zulip_service.py` (`registerMessages`/`manageMessages`) so the queue actually receives edit events.
- Fixed `convert_zulip_upload_links` in `ryzom_service.py`: the regex used to drop the surrounding `[alt](...)`/`![alt](...)` markdown brackets when making `/user_uploads/...` links absolute, leaving a bare `!https://...` that Zulip does not render as an image. The brackets are now preserved.
- In `zulip_fetcher.py`, the `!` is now stripped from image markdown (`![alt](url)` → `[alt](url)`) as soon as a Zulip message is ingested: Zulip still auto-embeds the image from a plain link, and this sidesteps every downstream issue caused by the `!` (DeepL typographic spacing, upload-link conversion, etc.) — this covers the chantier "Protéger la syntaxe d'image markdown avant traduction DeepL" via a simpler mechanism than the originally planned `<x>` tag wrapping.
- Added `RYZOM_DEBUG`-prefixed tracing prints across the pipeline (fetch, dispatch, translate, send) to help diagnose the translation/edit flow in production logs.

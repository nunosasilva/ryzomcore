-- For the tests: the two functions of the client for the emojis, with a few of them. EmojiMode: "image", "font" or "text",
-- the setting of the chat.

EmojiMode = "image"

local EMOJIS = {
	alien = { "👽", "emoji_u1f47d.tga" },
	heart = { "❤", "emoji_u2764.tga" },
	flag_fr = { "🇫🇷", "emoji_u1f1eb_1f1f7.tga" }
}

function getEmoji(name)
	assert(type(name) == "string")
	local emoji = EmojiMode ~= "text" and EMOJIS[name]
	if emoji then
		return emoji[1], EmojiMode == "image" and emoji[2] or nil
	end
end

function emojisToNames(text, all)
	assert(type(text) == "string" and type(all) == "boolean")
	for name, emoji in pairs(EMOJIS) do
		if all or emoji[1]:find("[\240-\244]") then
			text = text:gsub(emoji[1], ":" .. name .. ":")
		end
	end
	return text
end

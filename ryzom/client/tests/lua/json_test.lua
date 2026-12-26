-- Covers: json.lua (Json). Run from any folder: lua ryzom/client/tests/lua/json_test.lua

local folder = arg[0]:match("^(.*)/[^/]*$") or "."
dofile(folder .. "/../../data/gamedev/interfaces_v3/json.lua")

local failures, checks = 0, 0
local function equal(name, value, expected)
	checks = checks + 1
	if value ~= expected then
		failures = failures + 1
		print(("FAILED %s: %q instead of %q"):format(name, tostring(value), tostring(expected)))
	end
end

local function decode(name, json, expected)
	equal(name, Json.decode('"' .. json .. '"'), expected)
end

local function refused(name, json)
	equal(name, (pcall(Json.decode, json)), false)
end

-- Escapes
decode("plain text", "Homin", "Homin")
decode("empty text", "", "")
decode("simple escapes", [[\"\\\/\b\f\n\r\t]], "\"\\/\b\f\n\r\t")
decode("accents", [[\u00e9t\u00C9]], "\195\169t\195\137")
decode("three bytes", [[\u20ac]], "\226\130\172")
decode("surrogate pair", [[a\ud83d\ude00b]], "a\240\159\152\128b")
decode("accent and surrogate pair", [[\u00e9\ud83d\ude00\n]], "\195\169\240\159\152\128\n")

-- A backslash of the player before a letter that looks like an escape
decode("backslash u", [[C:\\users]], "C:\\users")
decode("backslash u and an accent", [[C:\\users \u00e9]], "C:\\users \195\169")
decode("backslash u and four digits", [[\\u00e9 \u00e9]], "\\u00e9 \195\169")
decode("backslash and a surrogate pair", [[\\ud83d\\ude00 \ud83d\ude00]], "\\ud83d\\ude00 \240\159\152\128")
decode("backslash n", [[C:\\new\n]], "C:\\new\n")
decode("escaped backslash given by its code", [[\u005cn \u005cu00e9]], "\\n \\u00e9")
decode("two backslashes", [[\\\\u00e9]], "\\\\u00e9")
decode("backslash at the end", [[\u00e9\\]], "\195\169\\")

-- In a table, and there and back
local answer = Json.decode([[{"a\\u":"C:\\users\\\u00e9","n":[1,-2.5,true,"\\"],"last":"x"}]])
equal("key", answer["a\\u"], "C:\\users\\\195\169")
equal("number", answer.n[2], -2.5)
equal("text in an array", answer.n[4], "\\")
equal("after it", answer.last, "x")
for _, text in ipairs({ "C:\\users\\\195\169", "\\u00e9", "\\\\", "\1\31\"\\n\n", ("\195\169\\u"):rep(20000) }) do
	equal("there and back", Json.decode(Json.encode({ text = text })).text, text)
end

-- Refused
refused("text not closed", [["abc]])
refused("text closed by an escaped quote", [["abc\"]])
refused("backslash at the very end", [["abc\]])
refused("unknown escape", [["\x"]])
refused("short unicode escape", [["\u00e"]])
refused("not hexadecimal", [["\u00zz"]])
refused("control character", '"a\nb"')

if failures > 0 then
	print(failures .. " FAILED of " .. checks)
	os.exit(1)
end
print("OK: " .. checks .. " checks")

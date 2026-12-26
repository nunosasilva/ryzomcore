-- Covers: bbcode.lua (BBCode:toHtml). Run from any folder: lua ryzom/client/tests/lua/bbcode_test.lua

local folder = arg[0]:match("^(.*)/[^/]*$") or "."
local language = "fr"
function getClientCfg(name)
	assert(name == "LanguageCode")
	return language
end
dofile(folder .. "/fake_emojis.lua")
dofile(folder .. "/../../data/gamedev/interfaces_v3/bbcode.lua")

local failures, checks = 0, 0

local function fail(name, message)
	failures = failures + 1
	print("FAILED: " .. name .. "\n    " .. message)
end

local function equal(name, text, expected)
	checks = checks + 1
	local html = BBCode:toHtml(text)
	if html ~= expected then
		fail(name, "text:     " .. text .. "\n    expected: " .. expected .. "\n    got:      " .. html)
	end
end

------------------------------------------------------------------------------------------------------------
-- What the client may receive: these elements, these attributes, these values, and every element closed in its order

local ELEMENTS = {
	strong = {}, em = {}, u = {}, del = {}, p = {}, pre = {}, ul = {}, li = {}, tr = {},
	h1 = {}, h2 = {}, h3 = {}, h4 = {}, h5 = {}, h6 = {},
	font = { color = "^[A-Za-z#][A-Za-z0-9]*$", size = "^%d+$" },
	img = { src = "^emoji_[0-9a-z_]+%.tga$", style = "^width: 1%.2em; height: 1%.2em$" },
	a = { href = "^https://app%.ryzom%.com[/?#][^|%s]*$" },
	table = { width = "^%d+%%?p?x?$", border = "^%d+$", cellpadding = "^0$", cellspacing = "^0$", bgcolor = "^[A-Za-z#][A-Za-z0-9]*$" },
	td = {
		width = "^%d+%%?p?x?$", height = "^%d+%%?p?x?$", align = "^[a-z]+$", valign = "^[a-z]+$", bgcolor = "^[A-Za-z#][A-Za-z0-9]*$",
		colspan = "^%d+$", rowspan = "^%d+$", style = "^border: 1px solid #888888; padding: 3px %d+px$"
	}
}

-- nil when the HTML is safe, else what is wrong
local function wrongIn(html)
	local stack, position = {}, 1
	while true do
		local first, last = html:find("<[^>]*>", position)
		local between = html:sub(position, (first or #html + 1) - 1)
		if between:find("[<>\"']") then
			return "a character is not escaped: " .. between:sub(1, 200)
		end
		if first == nil then
			break
		end
		local tag = html:sub(first + 1, last - 1)
		position = last + 1
		if tag:sub(1, 1) == "/" then
			if table.remove(stack) ~= tag:sub(2) then
				return "<" .. tag .. "> closes nothing: " .. html:sub(1, 300)
			end
		elseif tag ~= "br" then
			local element, attributes = tag:match("^(%w+)(.*)$")
			if element == nil or ELEMENTS[element] == nil then
				return "element refused: <" .. tag .. ">"
			end
			local rest = attributes:gsub(' ([a-z]+)="([^"]*)"', function(key, value)
				local pattern = ELEMENTS[element][key]
				-- an address may stop after its host
				return pattern and (value:match(pattern) or key == "href" and (value .. "/"):match(pattern)) and "" or nil
			end)
			if rest ~= "" then
				return "attribute refused: <" .. tag .. ">"
			end
			if element ~= "img" then
				table.insert(stack, element)
			end
		end
	end
	return #stack > 0 and "<" .. stack[#stack] .. "> is not closed: " .. html:sub(1, 300) or nil
end

-- The check itself sees what it is made for
for _, html in ipairs({
	"<lua>x()</lua>", "<script>", "<img src=\"x\">", "<strong>a", "a</strong>", "<strong><em>a</strong></em>", "a\"b", "a<b", "a>b",
	"<a href=\"ah:lua:x()\">a</a>", "<a href=\" ah:lua:x()\">a</a>", "<a href=\"https://app.ryzom.com.example.com/\">a</a>",
	"<a href=\"https://app.ryzom.com/|name=x\">a</a>", "<strong onclick=\"x\">a</strong>", "<font color=\"red\" onclick=\"x\">a</font>",
	"<font color=red>a</font>", "<td style=\"background-image: url(x)\">a</td>"
}) do
	checks = checks + 1
	if wrongIn(html) == nil then
		fail("the check", "it accepts " .. html)
	end
end

local function safe(name, text)
	checks = checks + 1
	local html = BBCode:toHtml(text)
	local wrong = wrongIn(html)
	if wrong then
		fail(name, wrong)
	end
	return html
end

------------------------------------------------------------------------------------------------------------
-- The tags

equal("plain text", "Bonjour à toutes & à tous", "Bonjour à toutes &amp; à tous")
equal("line breaks", "a\r\nb\n\nc", "a<br>b<br><br>c")
equal("control characters", "a\1b\0c", "abc")
equal("entities typed by the player", "&lt;b&gt; &amp;", "&amp;lt;b&amp;gt; &amp;amp;")
equal("b i u s", "[b]a[/b][i]b[/i][u]c[/u][s]d[/s]", "<strong>a</strong><em>b</em><u>c</u><del>d</del>")
equal("case of the tags", "[B]a[/b]", "<strong>a</strong>")
equal("nested", "[b]a[i]b[/i]c[/b]", "<strong>a<em>b</em>c</strong>")
equal("closing tag with a name", "[b]a[/b=x]", "<strong>a</strong>")

equal("color name", "[color=red]a[/color]", '<font color="red">a</font>')
equal("color code", "[color=#Ff0000]a[/color]", '<font color="#Ff0000">a</font>')
equal("wrong color", "[color=#ff0000;x]a[/color]", '<font color="#d0d0d0">a</font>')
equal("no color", "[color]a[/color]", "a")
equal("size number", "[size=1]a[/size]", '<font size="9">a</font>')
equal("size name", "[size=XX-Large]a[/size]", '<font size="32">a</font>')
equal("wrong size", "[size=900]a[/size]", '<font size="16">a</font>')

equal("title", "a\n[h1]b[/h1]\nc", "a<h1>b</h1>c")
equal("title with a color", "[h3 color=red]b[/h3]", '<h3><font color="red">b</font></h3>')
equal("title without level", "[h7]b[/h7]", "[h7]b[/h7]")
equal("paragraph", "[p]\na\n[/p]", "<p>a</p>")
equal("center", "[center]a[/center]",
	'<table width="100%" cellpadding="0" cellspacing="0"><tr><td align="center" valign="middle">a</td></tr></table>')
equal("list", "[list]\n[*] a\n[*]b[b]c[/b]\n[/list]", "<ul><li>a</li><li>b<strong>c</strong></li></ul>")
equal("list in a list", "[list][*]a[list][*]b[/list][*]c[/list]", "<ul><li>a<ul><li>b</li></ul></li><li>c</li></ul>")
equal("list without item", "[list]a[/list]", "a")
equal("item out of a list", "[*]a", "[*]a")
equal("item shown as text in a list", "[list][*]a[noparse][*]b[/noparse][/list]", "<ul><li>a&#91;*&#93;b</li></ul>")

local HEAD = '<table width="98%" cellpadding="0" cellspacing="0">'
local TITLE = '<tr><td bgcolor="#000000" style="border: 1px solid #888888; padding: 3px 5px"><font color="#d0d0d0">%s</font></td></tr>'
local BODY = '<tr><td bgcolor="#555555" style="border: 1px solid #888888; padding: 3px 10px"><font color="#d0d0d0">%s</font></td></tr></table>'
equal("quote", "[quote=Yubo]a[/quote]", HEAD .. TITLE:format("Yubo") .. BODY:format("a"))
equal("quote in words", "[quote The Kami]a[/quote]", HEAD .. TITLE:format("The Kami") .. BODY:format("a"))
equal("quote without author", "[quote]a[/quote]", HEAD .. BODY:format("a"))
equal("spoiler", "[spoiler]a[/spoiler]", HEAD .. TITLE:format("Spoiler") .. BODY:format("a"))
equal("spoiler with a title", "[spoiler=fin]a[/spoiler]", HEAD .. TITLE:format("Spoiler: fin") .. BODY:format("a"))

local TABLE = '<table width="100%" border="0" cellpadding="0" cellspacing="0">'
equal("table", "[table]\na| b |c\n d|[b]e|f[/b]\n[/table]", TABLE
	.. '<tr><td align="left" valign="middle">a</td><td align="center" valign="middle"> b </td><td align="left" valign="middle">c</td></tr>'
	.. '<tr><td align="right" valign="middle"> d</td><td align="left" valign="middle"><strong>e|f</strong></td></tr></table>')
equal("table with attributes", '[table width="50%" border=1 bgcolor=#000000 seprow=; sepcol=,]a,b;c[/table]',
	'<table width="50%" border="1" cellpadding="0" cellspacing="0" bgcolor="#000000">'
	.. '<tr><td align="left" valign="middle">a</td><td align="left" valign="middle">b</td></tr>'
	.. '<tr><td align="left" valign="middle">c</td></tr></table>')
equal("separator of the entities", "[table sepcol=;]a & b[/table]", TABLE .. '<tr><td align="left" valign="middle">a &amp; b</td></tr></table>')
equal("cell with attributes", "[table]#width=20%,align=right,bgcolor=red a[/table]",
	TABLE .. '<tr><td width="20%" align="right" valign="middle" bgcolor="red">a</td></tr></table>')
equal("cell with wrong attributes", "[table]#onmouseover=x,style=y,colspan=9999,valign=z,height=1em a[/table]",
	TABLE .. '<tr><td align="left" valign="middle">a</td></tr></table>')

equal("pre", "[pre]a  [b]b[/b][/pre]", "<pre>a  <strong>b</strong></pre>")
equal("code", "[code]a\n[b]b[/b][/code]", "<pre>a<br>&#91;b&#93;b&#91;/b&#93;</pre>")
equal("noparse", "[noparse][b]a[/b][/noparse]", "&#91;b&#93;a&#91;/b&#93;")

equal("link", "[url=https://app.ryzom.com/app_guild/?a=1&b=2]g[/url]", '<a href="https://app.ryzom.com/app_guild/?a=1&amp;b=2">g</a>')
equal("link without text", "[url]https://app.ryzom.com/x[/url]", '<a href="https://app.ryzom.com/x">https://app.ryzom.com/x</a>')
equal("link between quotes", '[url="https://app.ryzom.com"]a[/url]', '<a href="https://app.ryzom.com">a</a>')
equal("link in capitals", "[url=HTTPS://APP.Ryzom.com/X]a[/url]", '<a href="https://app.ryzom.com/X">a</a>')
equal("link to another site", "[url=https://example.com/a]b[/url]", 'b <font color="#888888">(https://example.com/a)</font>')
equal("other site without text", "[url]https://example.com/a[/url]", "https://example.com/a")
equal("image", "[img]https://example.com/a.png[/img]", "https://example.com/a.png")
equal("profile", "[profile]Ab Cd[/profile]", '<a href="https://app.ryzom.com/app_profile/?ptype=1&amp;pname=Ab%20Cd">Ab Cd</a>')
equal("tags that need the server", "[mail]a[/mail] [wiki=x]b[/wiki] [date]c[/date]", "a b c")
equal("unknown tag", "[reward=1]a[/reward] [raw]b[/raw]", "[reward=1]a[/reward] [raw]b[/raw]")

equal("lang", "a[lang=fr]b[/lang][lang=en]c[/lang][lang]d[/lang]", "abd")
equal("lang except", "[lang=~fr,de]a[/lang][lang=~en]b[/lang]", "b")
equal("lang in the text", "[lang=|]fr|a[/lang][lang=|]en|b[/lang]", "a")
language = "EN"
equal("lang of another player", "[lang=fr]b[/lang][lang=en]c[/lang]", "c")
language = "fr"

-- A whole text: what is before the languages, then the one of the client, else English, else the first with a text
local function page(name, text, expected)
	checks = checks + 1
	local html = BBCode:toPage(text)
	if html ~= expected then
		fail(name, "text:     " .. text .. "\n    expected: " .. expected .. "\n    got:      " .. html)
	end
end
page("no language", "a [b]b[/b]", "a <strong>b</strong>")
page("own language", "a[EN]b[fr] c[de]d", "ac")
page("own language twice", "[fr]a[en]b[FR]c", "ac")
page("English for the others", "[de]a[en] b[fr]\n", "b")
page("else the first with a text", "[en]\n[ru] [de]a[es]b", "a")
page("the empty template", "[en]\n[fr]\n[de]", "")
page("only a text before the empty template", "a\n[en]\n[fr]\n[de]", "a<br>")
page("not a language", "[xx]a[it]b[fr]c", "[xx]a[it]bc")
page("a tag never closed stays in its language", "[b]a[fr][i]b[en]c", "[b]a[i]b")
language = "es"
page("English for a Spanish player", "[fr]a[en]b", "b")
language = "fr"

local ALIEN = '<img src="emoji_u1f47d.tga" style="width: 1.2em; height: 1.2em">'
equal("emoji", ":alien:", ALIEN)
equal("emojis and colons", "a:alien:b::alien:: :x:alien:heart:", "a" .. ALIEN .. "b:" .. ALIEN .. ": :x" .. ALIEN .. "heart:")
equal("emoji of the keyboard", "👽[b]❤[/b]", ALIEN .. "<strong>" .. ALIEN:gsub("1f47d", "2764") .. "</strong>")
equal("emoji in the title of a list", "[list][*]:alien:[/list]", "<ul><li>" .. ALIEN .. "</li></ul>")
equal("the name of the image is never cut", "[table sepcol=e seprow=_]a:alien:e:alien:[/table]", TABLE .. '<tr><td align="left" valign="middle">a'
	.. ALIEN .. '</td><td align="left" valign="middle">' .. ALIEN .. "</td></tr></table>")
equal("emoji in a code", "[code]:alien:[/code][noparse]:alien:[/noparse]", "<pre>:alien:</pre>:alien:")
equal("emoji in an address", "[url=https://app.ryzom.com/:alien:]a[/url]", '<a href="https://app.ryzom.com/:alien:">a</a>')
equal("unknown emoji", ":dragon: a:b", ":dragon: a:b")
EmojiMode = "font"
equal("emoji of the font", ":alien:", "👽")
EmojiMode = "text"
equal("emoji as text", ":alien: 👽", ":alien: :alien:")
EmojiMode = "image"

equal("never closed", "[b]a[i]b[/i]", "[b]a<em>b</em>")
equal("closed in the wrong order", "[b]a[i]b[/b]c[/i]", "<strong>a[i]b</strong>c[/i]")
equal("code never closed", "[code]a[b]b[/b]", "[code]a<strong>b</strong>")
equal("closed without being open", "a[/b]", "a[/b]")
equal("lonely brackets", "[[b]a[/b]] [ ] [", "[<strong>a</strong>] [ ] [")

------------------------------------------------------------------------------------------------------------
-- Hostile texts

for _, address in ipairs({
	"ah:lua:game:x()", " ah:lua:x()", "\tah:lua:x()", "javascript:x", "http://app.ryzom.com/", "https://app.ryzom.com.example.com/",
	"https://app.ryzom.com@example.com/", "https://app.ryzom.com:80@example.com", "https://app.ryzom.com\\@example.com", "//app.ryzom.com/",
	"https://app.ryzom.com/|name=ui:interface:web", "https://app.ryzom.com/a b", "https://app.ryzom.com/?a=1&redirect=https://example.com",
	"https://app.ryzom.com/?x=/start/app_REDIRECT.php", "https://app.ryzom.com/" .. ("a"):rep(3000)
}) do
	for _, text in ipairs({ "[url=" .. address .. "]x[/url]", "[url]" .. address .. "[/url]", "[url=\"" .. address .. "\"][/url]" }) do
		local html = safe("address " .. address:sub(1, 60), text)
		if html and html:find("<a", 1, true) then
			fail("address " .. address:sub(1, 60), "it can be clicked: " .. html)
		end
	end
end

for _, text in ipairs({
	"<lua>x()</lua>", "[b]<lua>x()</lua>[/b]", "[noparse]<lua>x()</lua>[/noparse]", "[code]</pre><lua>x()</lua>[/code]",
	"[color=\"><lua>x()</lua>]a[/color]", "[color=red\" onclick=\"x]a[/color]", "[h1 color=red><lua>]a[/h1]", "[size=1\"><a href='ah:lua:x()']a[/size]",
	"[url=https://app.ryzom.com/\"><lua>x()</lua>]a[/url]", "[url=https://app.ryzom.com/'onclick='x']a[/url]", "[profile]\"><lua>x()</lua>[/profile]",
	"[quote=<lua>x()</lua>]a[/quote]", "[quote=\"</td>]a[/quote]", "[spoiler=<img src=x>]a[/spoiler]", "[img]\"><lua>x()</lua>[/img]",
	"[table width=\"1><lua>\" border=x bgcolor=<b>]a[/table]", "[table]#bgcolor=\"><lua>x()</lua> a[/table]", "[table]#<b> a|#a[/table]",
	"[table sepcol=o][color=red]foo[/color]o[url=https://app.ryzom.com/o]o[/url][/table]", "[table seprow=\" sepcol=<][b]a\"<[/b][/table]",
	"[table sepcol=&]a&b<c[/table]", "[table sepcol=a sepcol==]a=&amp;[/table]", "[table sepcol=%w]a%wb[/table]", "[table][table]a|b\nc[/table]|d[/table]",
	"[list][*]a[b][*]b[/b][/list]", "[list][b][*][/list][/b]", "[lang=|]<fr|a[/lang]", "[lang=|]fr[b]|a[/b][/lang]",
	"[b][i][u][s][p][/b][/i][/u][/s][/p]", "[code][noparse][/code][/noparse]", "&#60;lua&#62;", "[url]&#97;h:lua:x()[/url]"
}) do
	safe(text, text)
end

-- Any sequence of these pieces gives safe elements, all closed
local PIECES = {
	"[b]", "[/b]", "[i]", "[/i]", "[color=red]", "[/color]", "[size=2]", "[/size]", "[h1 color=blue]", "[/h1]", "[list]", "[*]", "[/list]",
	"[quote=a\"b]", "[/quote]", "[spoiler]", "[/spoiler]", "[table sepcol=t]", "[table]", "[/table]", "|", "\n", " ", "#align=right,bgcolor=\"red ",
	"[code]", "[/code]", "[noparse]", "[/noparse]", "[url=https://app.ryzom.com/a?b=c]", "[url=x", "[/url]", "[lang=|]", "[/lang]", "fr|", "<lua>", "\"",
	":alien:", ":", "👽", "alien:", "[table sepcol=. seprow=_]", "[lang=e]", "[quote=:alien:]", "[url=https://app.ryzom.com/:alien:]",
	"'", "&", ";", "ah:lua:x()", "]", "[", "[/", "=", "text", "[center]", "[/center]", "[pre]", "[/pre]", "[p]", "[/p]", "é"
}
math.randomseed(20261223)
for i = 1, 20000 do
	local parts = {}
	for j = 1, math.random(1, 25) do
		parts[j] = PIECES[math.random(#PIECES)]
	end
	local text = table.concat(parts)
	safe("random " .. text, text)
	if failures > 10 then
		break
	end
end

-- The longest biography never takes long, whatever it holds
local LENGTH = 65535
for _, piece in ipairs({
	"[", "]", "[ ", "[b]", "[/b]", "[b][/i]", "[code]", "[code][/code]", "[url]", "[url][/url]", "[url=", "[list]", "[*]", "[table]", "|", "a|\n",
	"[table]a|b[/table]", "[quote][/quote]", "[quote]", "[lang=|]", " ", "\n", "\n ", "&", "<", "?", ":", ":alien:", ":a", "👽", "#a", "#", "[url=https://app.ryzom.com/]?", "é"
}) do
	for _, around in ipairs({ { "", "" }, { "[table]", "[/table]" }, { "[list]", "[/list]" }, { "[url]https://app.ryzom.com/", "[/url]" },
		{ ("[table]"):rep(29), ("[/table]"):rep(29) }, { "[p]", "x[/p]" }, { "[table]#", "[/table]" } }) do
		local text = around[1] .. piece:rep(math.floor((LENGTH - #around[1] - #around[2]) / #piece)) .. around[2]
		local start = os.clock()
		local html = safe("long " .. around[1]:sub(1, 20) .. piece, text)
		local time = os.clock() - start
		if time > 1.5 then
			fail("long " .. around[1]:sub(1, 20) .. piece, "it takes " .. time .. " s")
		end
		if html and #html > 40 * LENGTH then
			fail("long " .. around[1]:sub(1, 20) .. piece, "the HTML holds " .. #html .. " bytes")
		end
	end
end

if failures > 0 then
	print(failures .. " FAILED of " .. checks)
	os.exit(1)
end
print("OK: " .. checks .. " checks")

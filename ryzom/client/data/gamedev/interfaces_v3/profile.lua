-- The profile of the players: what profile.xml cannot say itself. Tab "Info" of the identity window (the player connected,
-- who can change it) and window profile_player (another player, read only).

if Profile == nil then
	Profile = {
		WindowId = "ui:interface:profile_player",
		player = nil -- the one that the window shows
	}
end

-- Texts of the reasons of the API to refuse a field
local REASONS = { too_long = "uiProfileTooLong", bad_chars = "uiProfileBadChars", bad_avatar = "uiProfileBadAvatar" }

local FIELDS = {
	fullname = "uiProfileFullname",
	avatar = "uiProfileAvatar",
	birthday = "uiProfileBirthday",
	parents = "uiProfileParents",
	marriedwith = "uiProfileMarried",
	childrens = "uiProfileChildren",
	biography = "uiProfileBiography"
}

------------------------------------------------------------------------------------------------------------
-- Texts (api_format)

-- The client knows the titles in its own language. title: the text of the API, for a title that the client does not know.
function Profile:getTitle(title, answer)
	local name = (answer.title_id or "") ~= "" and getTitleName(answer.title_id, false) or ""
	return name:find("<NotExist:", 1, true) and title or name ~= "" and name or title
end

-- The game knows the title of the player connected before the API does.
function Profile:getOwnTitle(title, answer)
	local name = getPlayerTitle()
	if name == "" or name:find("<NotExist:", 1, true) then
		name = self:getTitle(title, answer)
	end
	-- before the answer of the API, he may have one that the game has not given yet
	return name ~= "" and name or answer.version and ApiBinding:translate("uiProfileNoTitle") or ""
end

function Profile:getProblemText(text, problem)
	local field = FIELDS[problem.field]
	if REASONS[problem.reason] then
		return (ApiBinding:translate(REASONS[problem.reason]):gsub("%%s", function()
			return field and ApiBinding:translate(field) or "?"
		end))
	end
	return ApiBinding:translate(problem.status == 404 and "uiProfileUnknown" or "uiProfileUnavailable")
end

------------------------------------------------------------------------------------------------------------
-- Windows

-- Opens the window of a player, or closes it when it already shows him (called by the action handler show_hide)
function Profile:open(name)
	local window = getUI(self.WindowId)
	if window.active and self.player and self.player:lower() == name:lower() then
		window.active = false
		return
	end

	self.player = name
	local profile = window:find("content"):find("profile")
	profile:find("view").active = false
	-- the groups that the page accepts, it checks them again
	local privileges = getPlayerPrivs() or ""
	local rewards = profile:find("view"):find("head"):find("rewards")
	rewards.active = false
	for _, group in ipairs({ ":DEV:", ":SGM:", ":GM:", ":SEM:", ":EM:", ":EG:" }) do
		rewards.active = rewards.active or privileges:find(group, 1, true) ~= nil
	end
	local path = self.WindowId .. ":content:profile"
	ApiBinding:setParams(path, { player = name })
	ApiBinding:setParams(path .. ":view:notes", { player = name })
	window.active = true
	setTopWindow(window)
end

-- The catalog where the player connected chooses his title
function Profile:openTitles()
	ArkMissionCatalog:OpenCat("title", "https://app.ryzom.com/app_arcc/index.php?action=mScript_Run&script=10626&command=reset_all")
	local catalog = getUI(ArkMissionCatalog.window_id)
	catalog.active = true
	catalog.opened = true
	setTopWindow(catalog)
end

-- The web page of the profile, where the staff of the game gives the rewards
function Profile:openRewards()
	runAH(nil, "show_hide", "profile|pname=" .. self.player .. "|ptype=1|web=1")
end

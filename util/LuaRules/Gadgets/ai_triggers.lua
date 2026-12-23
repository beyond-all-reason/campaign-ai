local gadget = gadget ---@type Gadget

function gadget:GetInfo()
	return {
		name = "AI intent",
		desc = "Intent showcase",
		author = "rlcevg",
		date = "Aug 2026",
		license = "GNU GPL, v2 or later",
		layer = 999,
		enabled = true,
	}
end


local aiMsg = VFS.Include("luarules/utilities/campaign_ai_msg.lua")


if gadgetHandler:IsSyncedCode() then

function gadget:RecvSkirmishAIMessage(teamID, dataStr)
-- 	Spring.Echo("gadget | teamID: " .. teamID .. " | dataStr: " .. dataStr)
	local prefix = aiMsg.Signal.PREFIX

	if dataStr:sub(1, #prefix) ~= prefix then
		return
	end

	SendToUnsynced("AiHandleCall", teamID, dataStr:sub(#prefix + 1))
end

-----------------------------------------
else  -- not gadgetHandler:IsSyncedCode()
-----------------------------------------

local triggers = {
	[tostring(aiMsg.Signal.SQUAD_FINISHED)] = function(teamID, dataStr)
		-- "ai_squad_finished:<squadID>"
		local squadID = tonumber(dataStr)
		Spring.Echo("Squad Finished: " .. tostring(squadID))

		if not squadID or squadID > 100 then
			return
		end

		local msg = aiMsg.MsgBuilder.new()
			:cmdValue(aiMsg.Topic.SQUAD_ID, squadID)
-- 			:cmdValue(aiMsg.Topic.SQUAD_TASK, aiMsg.Task.ATTACK)
			:cmdDictArray(aiMsg.Topic.SQUAD_PARAMS, aiMsg.Squad.POSITION, {881, 6507})
			:toString()
		Spring.SendSkirmishAIMessage(teamID, msg)
	end,

	[tostring(aiMsg.Signal.SQUAD_DISBANDED)] = function(teamID, dataStr)
		-- "ai_squad_disbanded:<squadID>;<isRepeated>"
		local squadID, isRepeated = dataStr:match("^(%d+);(%d)$")
		Spring.Echo("Squad Disbanded: " .. squadID .. (isRepeated == "1" and " (gathers again)" or " (gone)"))
	end,

	[tostring(aiMsg.Signal.SQUAD_RETREATED)] = function(teamID, dataStr)
		-- "ai_squad_retreated:<squadID>"
		local squadID = tonumber(dataStr)
		Spring.Echo("Squad Retreated: " .. tostring(squadID))
	end,

	[tostring(aiMsg.Signal.SQUAD_POINT_REACHED)] = function(teamID, dataStr)
		-- "ai_squad_point_reached:<squadID>"
		local squadID = tonumber(dataStr)
		Spring.Echo("Squad Point Reached: " .. tostring(squadID))
	end,
}

local function HandleAiCall(cmd, teamID, dataStr)
	local actName = dataStr:match("^([^:]*)")
-- 	Spring.Echo("HandleAiCall: " .. dataStr .. " | " .. actName)
	if triggers[actName] then
		triggers[actName](teamID, dataStr:sub(#actName + 2))
	end
end

function gadget:Initialize()
	Spring.Echo("Initialize AI Intent")
	gadgetHandler:AddSyncAction("AiHandleCall", HandleAiCall)
end

function gadget:Shutdown()
	Spring.Echo("Shutdown AI Intent")
	gadgetHandler:RemoveSyncAction("AiHandleCall")
end

end

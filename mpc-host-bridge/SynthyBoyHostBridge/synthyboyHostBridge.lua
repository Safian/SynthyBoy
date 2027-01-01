-- SynthyBoy - optional MPC OS 3.11+ Lua host bridge (Scripting Interface 1.0).
-- Copyright (C) 2026 Safian Szabolcs
-- SPDX-License-Identifier: AGPL-3.0-or-later
--
-- Pure-Lua companion script installed into:
--   <User internal storage>/MPC Documents/Devices/SynthyBoyHostBridge/
-- Requires Preferences > Enhancements > Enable Enhancements + Unverified Controller Scripts.
-- Auto-loads via built-in MPC MIDI port matching without external hardware or rootfs edits.
--
-- MPC OS 3.11.0.12 exposes no Read/Write methods on mpc.filesystem and exports no lua_* C API
-- symbols from /usr/bin/MPC. Instead, synthyboy_mpc.so writes /tmp/synthyboy-host-cmd.lua
-- (read via global loadfile) and exports seven no-arg C callbacks bound via package.loadlib
-- that update in-process atomics inside the same /usr/bin/MPC process.

----------------------------------------- CONSTANTS -------------------------------------------

local DEVICE = "synthyboyHostBridge"
local LUA_CMD_PATH = "/tmp/synthyboy-host-cmd.lua"

local TIMER_MS = 50
local HEARTBEAT_MS = 250

------------------------------------- SHARED VARIABLES ----------------------------------------

local listened = {}
local loaded = false
local boundSo = ""
local cb = {}
local lastCmdSeq = nil   -- nil: the command file was not read yet
local lastHeartbeatMs = -HEARTBEAT_MS
local lastMode = ""
local lastPopup = ""
local os311Sent = false

----------------------------------------- HELPERS ---------------------------------------------

local function resetState()
    listened = {}
    loaded = false
    boundSo = ""
    cb = {}
    lastCmdSeq = nil
    lastHeartbeatMs = -HEARTBEAT_MS
    lastMode = ""
    lastPopup = ""
    os311Sent = false
end

local function safeGet(fn, fallback)
    local ok, v = pcall(fn)
    if ok and v ~= nil then
        return v
    end
    return fallback
end

local function nowMs()
    return safeGet(function()
        return synthyboyHostBridge.timer.Now()
    end, 0)
end

local function bindCallbacks(soPath)
    if type(soPath) ~= "string" or soPath == "" or soPath == boundSo then
        return
    end
    if type(package) ~= "table" or type(package.loadlib) ~= "function" then
        return
    end
    local names = {
        "sb_bridge_heartbeat",
        "sb_bridge_os_311",
        "sb_bridge_mode_track_edit",
        "sb_bridge_mode_other",
        "sb_bridge_popup_none",
        "sb_bridge_popup_qlinks",
        "sb_bridge_popup_other",
    }
    local nextCb = {}
    for _, name in ipairs(names) do
        local ok, fn = pcall(package.loadlib, soPath, name)
        if not ok or type(fn) ~= "function" then
            return
        end
        nextCb[name] = fn
    end
    cb = nextCb
    boundSo = soPath
    lastMode = ""
    lastPopup = ""
    os311Sent = false
end

local function callCb(name)
    local fn = cb[name]
    if type(fn) == "function" then
        pcall(fn)
    end
end

local function pushHostState(forceHeartbeat)
    if boundSo == "" then
        return
    end
    local mode = tostring(safeGet(function() return mpc.engineMode.CurrentMode.value end, ""))
    local popup = tostring(safeGet(function() return mpc.engineMode.CurrentPopup.value end, ""))
    if mode ~= lastMode then
        lastMode = mode
        if mode == "Track Edit" then
            callCb("sb_bridge_mode_track_edit")
        elseif mode ~= "" then
            callCb("sb_bridge_mode_other")
        end
    end
    if popup ~= lastPopup then
        lastPopup = popup
        if popup == "" or popup == "No Popup" then
            callCb("sb_bridge_popup_none")
        elseif popup == "Q-Links" then
            callCb("sb_bridge_popup_qlinks")
        else
            callCb("sb_bridge_popup_other")
        end
    end
    if not os311Sent then
        local ver = tostring(safeGet(function() return mpc.engine.Version() end, ""))
        if string.sub(ver, 1, 4) == "3.11" then
            callCb("sb_bridge_os_311")
            os311Sent = true
        end
    end
    local tNow = nowMs()
    if forceHeartbeat or (tNow - lastHeartbeatMs) >= HEARTBEAT_MS then
        callCb("sb_bridge_heartbeat")
        lastHeartbeatMs = tNow
    end
end

local function listenTo(prop, handler)
    local ok = pcall(function()
        prop:listen(handler, DEVICE)
    end)
    if ok then
        listened[#listened + 1] = prop
    end
end

local function stopListeningAll()
    for _, prop in ipairs(listened) do
        pcall(function()
            prop:stopListening(DEVICE)
        end)
    end
    listened = {}
end

--------------------------------------- COMMAND POLL ------------------------------------------

local function dispatchCommand(cmd)
    local op = cmd.cmd
    if op == "toast" then
        local text = tostring(cmd.text or "")
        local ttl = math.floor(tonumber(cmd.ttl) or 1500)
        if text ~= "" then
            local ok2 = pcall(function() mpc.ui.ShowTUIFeedback(text, ttl) end)
            if not ok2 then
                pcall(function() mpc.ui.ShowTUIFeedback(text) end)
            end
        end
    elseif op == "close_popup" then
        local popup = tostring(safeGet(function() return mpc.engineMode.CurrentPopup.value end, ""))
        if popup ~= "" and popup ~= "No Popup" then
            pcall(function() mpc.ui.popups.CloseCurrentPopup() end)
        elseif type(cmd.x) == "number" and type(cmd.y) == "number" and (cmd.x > 0 or cmd.y > 0) then
            local x = math.floor(cmd.x)
            local y = math.floor(cmd.y)
            pcall(function()
                mpc.tui.MouseDown(x, y)
                mpc.tui.MouseUp(x, y)
            end)
        end
    elseif op == "tui_tap" then
        if type(cmd.x) == "number" and type(cmd.y) == "number" then
            local x = math.floor(cmd.x)
            local y = math.floor(cmd.y)
            pcall(function()
                mpc.tui.MouseDown(x, y)
                mpc.tui.MouseUp(x, y)
            end)
        end
    elseif op == "mode" then
        if type(cmd.val) == "string" and cmd.val ~= "" then
            pcall(function() mpc.engineMode.RequestModeChange(cmd.val) end)
        end
    elseif op == "fkey" then
        local n = math.floor(tonumber(cmd.x) or 0)
        if n >= 1 and n <= 6 then
            local key = mpc.controlSurface["fKey" .. tostring(n)]
            if key ~= nil then
                pcall(function() key.Press() end)
            end
        end
    elseif op == "set_setting" then
        if type(cmd.key) == "string" and cmd.key ~= "" then
            pcall(function() mpc.engine.SetUserSetting(cmd.key, tostring(cmd.val or "")) end)
        end
    end
end

local function pollCommand()
    if type(loadfile) ~= "function" then
        return
    end
    local chunk = loadfile(LUA_CMD_PATH)
    if type(chunk) ~= "function" then
        return
    end
    local ok, cmd = pcall(chunk)
    if not ok or type(cmd) ~= "table" then
        return
    end
    if type(cmd.so) == "string" and cmd.so ~= "" then
        bindCallbacks(cmd.so)
    end
    local seq = cmd.seq
    if type(seq) ~= "number" then
        return
    end
    -- The file outlives the MPC application: its first command belongs to the run before (a close_popup would close Select Project).
    -- A lower number comes from a plugin that started again and counts from 0.
    if lastCmdSeq == nil then
        lastCmdSeq = seq
    elseif seq < lastCmdSeq then
        lastCmdSeq = 0
    end
    if seq > lastCmdSeq then
        lastCmdSeq = seq
        pcall(dispatchCommand, cmd)
    end
end

------------------------------------- LISTENERS -----------------------------------------------

local function registerListeners()
    listenTo(mpc.engineMode.CurrentMode, function()
        if loaded then pushHostState(true) end
    end)
    listenTo(mpc.engineMode.CurrentPopup, function()
        if loaded then pushHostState(true) end
    end)
end

--------------------------- REQUIRED FUNCTIONS -------------------------
---------------------------- Called from MPC ---------------------------

function synthyboyHostBridge.OnLoad()
    resetState()
    loaded = true
    registerListeners()
    pcall(pollCommand)
    pcall(pushHostState, true)
    pcall(function()
        synthyboyHostBridge.timer.Start(TIMER_MS)
    end)
end

function synthyboyHostBridge.OnUnload()
    loaded = false
    pcall(function()
        synthyboyHostBridge.timer.Stop()
    end)
    stopListeningAll()
    resetState()
end

function synthyboyHostBridge.HandleMIDINoteOn(channel, note, velocity)
end

function synthyboyHostBridge.HandleMIDINoteOff(channel, note, velocity)
end

function synthyboyHostBridge.HandleMIDICC(channel, cc, value)
end

function synthyboyHostBridge.HandleMIDISysex(sysexChars)
end

function synthyboyHostBridge.HandleTimer()
    if not loaded then return end
    pcall(pollCommand)
    pcall(pushHostState, false)
end

-- LinkoArts nitro: written by LinkoArts Launcher (Keys page), for single player only.
-- The launcher writes this file again at every start with the key the player chose, and takes it
-- out for a start on a server: a change made here does not last.
--
-- While driving, hold the key: the car speeds up on the game's own nitrous (its gauge empties as
-- it burns and fills again when let go). Only on the ground, only in a car the player is using.

local KEY = __KEY__ -- virtual-key code
local KEY_NAME = "__KEY_NAME__"

local TOP_SPEED = 68.0 -- m/s, about 245 km/h
local ACCEL = 26.0 -- m/s each second while held
local BURN = 0.25 -- of a full gauge each second while held
local REFILL = 0.12 -- of a full gauge each second while not

local charge = 1.0
local boosting = false
local in_vehicle = false
local shown_until = 0.0
local clock = 0.0

local function clamp(v: number, lo: number, hi: number): number
    if v < lo then
        return lo
    end
    if v > hi then
        return hi
    end
    return v
end

local function current_vehicle(): string?
    local ok_p, ped = pcall(vise.native.call, "PLAYER::PLAYER_PED_ID", "->h")
    if not ok_p or not vise.native.handle_valid(ped) then
        return nil
    end
    local ok_v, veh = pcall(vise.native.call, "PED::GET_VEHICLE_PED_IS_USING", "h,b->h", ped, false)
    if not ok_v or not vise.native.handle_valid(veh) then
        return nil
    end
    local ok_e, exists = pcall(vise.native.call, "ENTITY::DOES_ENTITY_EXIST", "h->b", veh)
    if not ok_e or not exists then
        return nil
    end
    return veh
end

if vise.native.available() then
    vise.log("linkoarts_nitro: ready, hold " .. KEY_NAME .. " in a car")
else
    vise.log("linkoarts_nitro: natives unavailable, idle")
end

vise.on_tick(function(dt: number)
    if not vise.native.available() then
        return
    end
    local step = clamp(if dt > 0.0 then dt else (1.0 / 60.0), 0.001, 0.1)
    clock += step
    local veh = current_vehicle()
    in_vehicle = veh ~= nil
    if veh == nil then
        boosting = false
        charge = clamp(charge + REFILL * step, 0.0, 1.0)
        return
    end
    local held = vise.input.is_key_down(KEY)
    local ok_w, on_wheels = pcall(vise.native.call, "VEHICLE::IS_VEHICLE_ON_ALL_WHEELS", "h->b", veh)
    if held and charge > 0.02 and ok_w and on_wheels then
        boosting = true
        shown_until = clock + 2.0
        charge = clamp(charge - BURN * step, 0.0, 1.0)
        local ok_s, speed = pcall(vise.native.call, "ENTITY::GET_ENTITY_SPEED", "h->f32", veh)
        local now = if ok_s then math.max(0.0, speed) else 0.0
        local target = math.min(TOP_SPEED, math.max(now, 8.0) + ACCEL * step)
        if target > now then
            pcall(vise.native.call, "VEHICLE::SET_VEHICLE_FORWARD_SPEED", "h,f32,b->", veh, target, false)
        end
        -- A car with the game's own nitrous shows the charge on its gauge.
        local ok_n, has = pcall(vise.native.call, "VEHICLE::_HAS_NITROUS", "h->b", veh)
        if ok_n and has then
            pcall(vise.native.call, "VEHICLE::_SET_NITROUS_LEVEL", "h,f32->", veh, charge)
        end
    else
        if boosting then
            shown_until = clock + 2.0
        end
        boosting = false
        charge = clamp(charge + REFILL * step, 0.0, 1.0)
    end
end)

vise.ui.on_hud(function()
    if not in_vehicle or (not boosting and clock > shown_until and charge >= 0.999) then
        return
    end
    local x, y, w = 1660, 1010, 220
    vise.ui.draw_rect(x, y, w, 26, 0.04, 0.07, 0.10, 0.80, 6.0)
    vise.ui.draw_rect(x + 8, y + 17, (w - 16) * charge, 4, 0.30, if boosting then 0.96 else 0.70, 1.00, 0.95, 2.0)
    vise.ui.draw_text(x + 8, y + 3, "NITRO  " .. KEY_NAME, 0.85, 0.92, 1.00, 0.95)
end)

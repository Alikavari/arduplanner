-- ArduPlanner read-only EKF3 source-set telemetry for ArduPilot 4.6.3.
-- No parameter writes, RC overrides or flight-control commands.
local function update()
    local value = 0
    local ekf_type = param:get("AHRS_EKF_TYPE")
    local enabled = param:get("EK3_ENABLE")
    local opts = param:get("EK3_SRC_OPTIONS")
    -- Do not claim a global set on newer firmware using per-core sources.
    if ekf_type == 3 and enabled == 1 and opts ~= nil and (opts & 8) == 0 then
        local index = ahrs:get_posvelyaw_source_set()
        if index == 0 or index == 1 or index == 2 then
            value = index + 1
        end
    end
    gcs:send_named_float("EKF3_SRC", value)
    return update, 1000
end
return update, 1000

local linking = require ("linking-utils")
local rates = { cvsd = 8000, msbc = 16000 }
local sco_nodes = {}

local function ensure_sco_node (factory, rate)
  local playback = factory == "api.bluez5.sco.sink"
  local name = string.format ("x5-sco-%s-%d", playback and "tx" or "rx", rate)
  if sco_nodes [name] then
    return
  end
  local node = Node ("adapter", {
    ["factory.name"] = playback and "api.alsa.pcm.sink" or "api.alsa.pcm.source",
    ["node.name"] = name,
    ["media.class"] = playback and "Audio/Sink/Internal" or "Audio/Source/Internal",
    ["api.alsa.path"] = playback and "hw:X5,10" or "hw:X5,11",
    ["audio.rate"] = rate,
    ["audio.format"] = "S16LE",
    ["audio.channels"] = 1,
    ["audio.position"] = "[MONO]",
    ["priority.session"] = -1,
  })
  if not node then
    return
  end
  sco_nodes [name] = node
  node:activate (Feature.Proxy.BOUND, function (_, err)
    if err then
      sco_nodes [name] = nil
    end
  end)
end

local function set_target (event, flags, target)
  flags.has_defined_target = true
  flags.has_node_defined_target = true
  flags.can_passthrough = false
  event:set_data ("target", target)
end

SimpleEventHook {
  name = "linking/xperia5-sco-targets",
  before = "linking/find-defined-target",
  interests = {
    EventInterest {
      Constraint { "event.type", "=", "select-target" },
      Constraint { "node.name", "#", "output.bluez_output.*" },
    },
    EventInterest {
      Constraint { "event.type", "=", "select-target" },
      Constraint { "node.name", "#", "input.bluez_input.*" },
    },
    EventInterest {
      Constraint { "event.type", "=", "select-target" },
      Constraint { "node.name", "#", "bluez_capture_internal.*" },
    },
  },
  execute = function (event)
    local _, items, _, properties, flags = linking:unwrap_select_target_event (event)
    local name = properties ["node.name"]
    local peer = name:match ("^bluez_capture_internal%.(.+)$")
    if peer then
      -- Feed the stock autoswitch microphone through the offload source of
      -- the same peer. Its ordinary policy still applies without offload.
      peer = peer:gsub ("[^%w_%-%.]", "_")
      for item in items:iterate {
        type = "SiLinkable",
        Constraint { "node.name", "#", "output.bluez_input." .. peer .. ".*" },
      } do
        local source = item:get_associated_proxy ("node")
        if source and rates [source.properties ["api.bluez5.codec"]]
            and linking.canLink (properties, item) then
          set_target (event, flags, item)
          return
        end
      end
      return
    end
    local playback = name:match ("^output%.") ~= nil
    local public_name = (playback and "input." or "output.") .. name:match ("^[^%.]+%.(.+)$")
    local public_item = items:lookup {
      type = "SiLinkable",
      Constraint { "node.name", "=", public_name },
    }
    local public_node = public_item and public_item:get_associated_proxy ("node")
    if not public_node then
      event:stop_processing ()
      return
    end
    local profile = public_node.properties ["api.bluez5.profile"]
    if profile and profile ~= "headset-head-unit" and profile ~= "headset-audio-gateway" then
      return
    end
    local rate = rates [public_node.properties ["api.bluez5.codec"]]
    if not rate then
      event:stop_processing ()
      return
    end
    local target_name = string.format ("x5-sco-%s-%d", playback and "tx" or "rx", rate)
    local target = items:lookup {
      type = "SiLinkable",
      Constraint { "node.name", "=", target_name },
    }
    if not target or not linking.canLink (properties, target) then
      event:stop_processing ()
      return
    end
    set_target (event, flags, target)
  end
}:register ()

-- WirePlumber 0.5.19 sets node.name before building the SCO offload
-- loopback. Keep the directional names used by its activation hook and
-- by the ALSA routing above.
local sco_direction = {
  ["api.bluez5.sco.sink"] = "input.",
  ["api.bluez5.sco.source"] = "output.",
}
local bluez_properties = Conf.get_section_as_properties ("monitor.bluez.properties")

SimpleEventHook {
  name = "monitor/bluez/xperia5-sco-loopback-names",
  after = "monitor/bluez/name-node",
  before = "monitor/bluez/create-offload-node",
  interests = {
    EventInterest { Constraint { "event.type", "=", "create-bluez-device-node" } },
  },
  execute = function (event)
    local factory = event:get_data ("factory")
    local direction = sco_direction [factory]
    if not direction or not bluez_properties:get_boolean ("bluez5.hw-offload-sco") then
      return
    end
    local properties = event:get_data ("node-properties")
    -- Open the ALSA path after the active session negotiates SCO.
    local rate = rates [properties ["api.bluez5.codec"]]
    if rate then
      ensure_sco_node (factory, rate)
    end
    local name = properties ["node.name"]
    if name and name:match ("^bluez_[io]") then
      properties ["node.name"] = direction .. name
      event:set_data ("node-properties", properties)
    end
  end,
}:register ()

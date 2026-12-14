#include "esphome/components/climate/climate_mode.h"
#include "esphome/core/log.h"
#include "esphome/core/helpers.h"
#include "tcl_climate.h"

#include <algorithm>

namespace esphome {
namespace tcl_climate {

template <typename T>
struct tcl_code_mapping {
  T esphome;
  const uint8_t response;
  const uint8_t request;
};

constexpr std::array<tcl_code_mapping<const char *>, 8> CUSTOM_FAN_MODES = {{
  { fan_modes::FAN_TURBO, 0x03, 0x05 },
  { fan_modes::FAN_MUTE, 0x01, 0x02 },
  { fan_modes::FAN_AUTO, 0x00, 0x00 },
  { fan_modes::FAN_1, 0x01, 0x02 },
  { fan_modes::FAN_2, 0x04, 0x06 },
  { fan_modes::FAN_3, 0x02, 0x03 },
  { fan_modes::FAN_4, 0x05, 0x07 },
  { fan_modes::FAN_5, 0x03, 0x05 },
}};

constexpr std::array<tcl_code_mapping<climate::ClimateMode>, 5> MODES = {{
  { climate::CLIMATE_MODE_COOL, 0x01, 0x03 },
  { climate::CLIMATE_MODE_DRY, 0x03, 0x02 },
  { climate::CLIMATE_MODE_FAN_ONLY, 0x02, 0x07 },
  { climate::CLIMATE_MODE_HEAT, 0x04, 0x01 },
  { climate::CLIMATE_MODE_AUTO, 0x05, 0x08 }
}};

constexpr std::array<tcl_code_mapping<const char *>, 9> HORIZONTAL_SWING_MODES= {{
	{ "Move full", 0x01, 0x01 },
	{ "Move left", 0x02, 0x02 },
	{ "Move mid", 0x03, 0x03 },
	{ "Move right", 0x04, 0x04 }
}};

constexpr std::array<tcl_code_mapping<const char *>, 9> HORIZONTAL_SWING_POSITIONS = {{
	{ "Fix left", 0x01, 0x01 },
	{ "Fix mid left", 0x02, 0x02 },
	{ "Fix mid", 0x03, 0x03 },
	{ "Fix mid right", 0x04, 0x04 },
	{ "Fix right", 0x05, 0x05 }
}};

constexpr std::array<tcl_code_mapping<const char *>, 7> VERTICAL_SWING_MODES = {{
	{ "Move full", 0x01, 0x01 },
	{ "Move upper", 0x02, 0x02 },
	{ "Move lower", 0x03, 0x03 }
}};

constexpr std::array<tcl_code_mapping<const char *>, 7> VERTICAL_SWING_POSITIONS = {{
	{ "Fix top", 0x01, 0x01 },
	{ "Fix upper", 0x02, 0x02 },
	{ "Fix mid", 0x03, 0x03 },
	{ "Fix lower", 0x04, 0x04 },
	{ "Fix bottom", 0x05, 0x05 }
}};

static constexpr uint8_t REQ_CMD[] = { 0xBB, 0x00, 0x01, 0x04, 0x02, 0x01, 0x00, 0xBD };
static constexpr uint8_t SET_CMD_BASE[35] = { 0xBB, 0x00, 0x01, 0x03, 0x1D, 0x00, 0x00, 0x64, 0x03, 0xF3 };
static constexpr int MAX_LINE_LENGTH = 100;
static constexpr int UPDATE_INTERVAL_MS = 450;

void TCLClimate::set_current_temperature(float current_temperature) {
  if (std::abs(this->current_temperature - current_temperature) < 0.1f) return;
  
  ESP_LOGD("TCL", "Current temperature updated to: %.1f°C", current_temperature);

  this->is_changed = true;
  this->current_temperature = current_temperature;
}

void TCLClimate::set_custom_fan_mode(const std::string &fan_mode) {
  // Use the protected setter method instead of direct access
  if (fan_mode == this->get_custom_fan_mode()) 
    return;
  
  ESP_LOGI("TCL", "Fan mode changed to: %s", fan_mode.c_str());

  this->is_changed = true;
  // Use the protected setter
  this->set_custom_fan_mode_(fan_mode.c_str());
}

void TCLClimate::set_mode(climate::ClimateMode mode) {
  if (this->mode == mode) return;

  const char* mode_str = "";
  switch (mode) {
    case climate::CLIMATE_MODE_OFF: mode_str = "OFF"; break;
    case climate::CLIMATE_MODE_COOL: mode_str = "COOL"; break;
    case climate::CLIMATE_MODE_HEAT: mode_str = "HEAT"; break;
    case climate::CLIMATE_MODE_FAN_ONLY: mode_str = "FAN ONLY"; break;
    case climate::CLIMATE_MODE_DRY: mode_str = "DRY"; break;
    case climate::CLIMATE_MODE_AUTO: mode_str = "AUTO"; break;
    default: mode_str = "UNKNOWN"; break;
  }
  ESP_LOGI("TCL", "Climate mode changed to: %s", mode_str);

  this->is_changed = true;
  this->mode = mode;
}

void TCLClimate::set_swing_mode(climate::ClimateSwingMode swing_mode) {
  if (this->swing_mode == swing_mode) return;

  const char* swing_str = "";
  switch (swing_mode) {
    case climate::CLIMATE_SWING_OFF: swing_str = "OFF"; break;
    case climate::CLIMATE_SWING_BOTH: swing_str = "BOTH"; break;
    case climate::CLIMATE_SWING_VERTICAL: swing_str = "VERTICAL"; break;
    case climate::CLIMATE_SWING_HORIZONTAL: swing_str = "HORIZONTAL"; break;
    default: swing_str = "UNKNOWN"; break;
  }
  ESP_LOGI("TCL", "Swing mode changed to: %s", swing_str);

  this->is_changed = true;
  this->swing_mode = swing_mode;
}

void TCLClimate::set_hswing_pos(const std::string &hswing_pos) {
  if (this->custom_state.hswing_pos == hswing_pos) return;

  ESP_LOGI("TCL", "Horizontal swing position: %s", hswing_pos.c_str());
  
  this->custom_state.hswing_pos = hswing_pos;
}

void TCLClimate::set_vswing_pos(const std::string &vswing_pos) {
  if (this->custom_state.vswing_pos == vswing_pos) return;

  ESP_LOGI("TCL", "Vertical swing position: %s", vswing_pos.c_str());

  this->custom_state.vswing_pos = vswing_pos;
}

void TCLClimate::set_target_temperature(float target_temperature) {
  if (std::abs(this->target_temperature - target_temperature) < 0.1f) return;

  // Log temperature change
  ESP_LOGI("TCL", "Target temperature changed to: %.1f°C", target_temperature);

  this->is_changed = true;
  this->target_temperature = target_temperature;
}

void TCLClimate::build_set_cmd(set_cmd_t& m_set_cmd) {
    
    // Manual assignment instead of struct initialization
    m_set_cmd.off_timer_en = 0;
    m_set_cmd.on_timer_en = 0;
    m_set_cmd.beep = 1;
    m_set_cmd.disp = 1;
    m_set_cmd.eco = this->preset == climate::CLIMATE_PRESET_ECO;
    m_set_cmd.turbo = this->preset == climate::CLIMATE_PRESET_BOOST;
    m_set_cmd.mute = this->get_custom_fan_mode() == fan_modes::FAN_MUTE;
    

    m_set_cmd.power = this->mode != climate::CLIMATE_MODE_OFF;
    if (this->mode != climate::CLIMATE_MODE_OFF) {
        const auto *it = std::ranges::find_if(MODES,
            [ mode = this->mode ]
            (const tcl_code_mapping<climate::ClimateMode>& x) -> bool { return mode == x.esphome; });

        if (it) {
            m_set_cmd.mode = it->request;
        }
    }

    // Temperature conversion
    m_set_cmd.temp = 31 - static_cast<uint8_t>(this->target_temperature);

    if (this->has_custom_fan_mode()) { 
        auto custom_mode = this->get_custom_fan_mode();

        const auto *it = std::ranges::find_if(
            CUSTOM_FAN_MODES,
            [ mode = custom_mode ]
            (const tcl_code_mapping<const char *>& x) -> bool { return mode == x.esphome; });

        if (it) {
            m_set_cmd.fan = it->request;
        }
    }

	if (! this->custom_state.hswing_pos.empty()) {
		const auto *it1 = std::ranges::find_if(HORIZONTAL_SWING_POSITIONS,
			[ mode = this->custom_state.vswing_pos ]
			(const tcl_code_mapping<const char *>& x) -> bool { return mode == x.esphome; });
		if (it1) {
			m_set_cmd.hswing_mv = 0;
			m_set_cmd.hswing_fix = it1->request;
		} 

		const auto *it2 = std::ranges::find_if(HORIZONTAL_SWING_MODES,
			[ mode = this->custom_state.vswing_pos ]
			(const tcl_code_mapping<const char *>& x) -> bool { return mode == x.esphome; });
		if (it2) {
			m_set_cmd.hswing_mv = it2->request;
			m_set_cmd.hswing_fix = 0;
		}		
	}

	if (! this->custom_state.vswing_pos.empty()) {
		const auto *it1 = std::ranges::find_if(VERTICAL_SWING_POSITIONS,
			[ mode = this->custom_state.vswing_pos ]
			(const tcl_code_mapping<const char *>& x) -> bool { return mode == x.esphome; });
		if (it1) {
			m_set_cmd.vswing_mv = 0;
			m_set_cmd.vswing_fix = it1->request;
		} 

		const auto *it2 = std::ranges::find_if(VERTICAL_SWING_MODES,
			[ mode = this->custom_state.vswing_pos ]
			(const tcl_code_mapping<const char *>& x) -> bool { return mode == x.esphome; });
		if (it2) {
			m_set_cmd.vswing_mv = it2->request;
			m_set_cmd.vswing_fix = 0;
		}		
	}

	switch (this->swing_mode) {
		case climate::CLIMATE_SWING_BOTH:
			m_set_cmd.hswing = 1;
			m_set_cmd.vswing= 1;
			break;

		case climate::CLIMATE_SWING_HORIZONTAL:
			m_set_cmd.hswing = 1;
			m_set_cmd.vswing = 0;
			break;

		case climate::CLIMATE_SWING_VERTICAL:
			m_set_cmd.hswing = 0;
			m_set_cmd.vswing = 1;
			break;

		case climate::CLIMATE_SWING_OFF:
			m_set_cmd.hswing = 0;
			m_set_cmd.vswing = 0;
			break;		
	}

    m_set_cmd.half_degree = 0;

    // Calculate XOR checksum
    m_set_cmd.xor_sum = TCLClimate::calculate_xor(reinterpret_cast<uint8_t *>(&m_set_cmd), sizeof(m_set_cmd)-1);
}

void TCLClimate::setup() {
  set_update_interval(UPDATE_INTERVAL_MS);
}

// Swing control methods from old code
void TCLClimate::control_vertical_swing(const std::string &swing_mode) {
  this->custom_state.vswing_pos = swing_mode;
  ready_to_send_set_cmd_flag = true;
}

void TCLClimate::control_horizontal_swing(const std::string &swing_mode) {
	this->custom_state.hswing_pos = swing_mode;
  	ready_to_send_set_cmd_flag = true;
}


void TCLClimate::control(const climate::ClimateCall &call) {
    if (call.get_mode().has_value()) {
        climate::ClimateMode climate_mode = *call.get_mode();
        ESP_LOGI("TCL", "Received mode control command: %d", static_cast<int>(climate_mode));
    }

    if (call.get_target_temperature().has_value()) {
        float temp = *call.get_target_temperature();
        ESP_LOGI("TCL", "Received temperature control command: %.1f°C", temp);
    }

    if (call.has_custom_fan_mode()) {
		auto fan_mode = call.get_custom_fan_mode();
        ESP_LOGI("TCL", "Received fan mode control command: %s", fan_mode.c_str());
    }

    ESP_LOGI("TCL", "Building and sending command to AC unit");
    
    ready_to_send_set_cmd_flag = true;
}

climate::ClimateTraits TCLClimate::traits() {
  auto traits = climate::ClimateTraits();
  traits.add_feature_flags(climate::CLIMATE_SUPPORTS_CURRENT_TEMPERATURE);
  traits.set_supported_modes({
    climate::CLIMATE_MODE_OFF,
    climate::CLIMATE_MODE_COOL,
    climate::CLIMATE_MODE_HEAT,
    climate::CLIMATE_MODE_FAN_ONLY,
    climate::CLIMATE_MODE_DRY,
    climate::CLIMATE_MODE_AUTO
  });
  traits.set_supported_fan_modes({
    climate::CLIMATE_FAN_AUTO,
    climate::CLIMATE_FAN_LOW,
    climate::CLIMATE_FAN_MEDIUM,
    climate::CLIMATE_FAN_HIGH,
    climate::CLIMATE_FAN_QUIET
  });
  traits.set_supported_custom_fan_modes({
    fan_modes::FAN_MUTE,
    fan_modes::FAN_AUTO,
    fan_modes::FAN_1,
    fan_modes::FAN_2,
    fan_modes::FAN_3,
    fan_modes::FAN_4,
    fan_modes::FAN_5
  });
  traits.set_supported_swing_modes({
    climate::CLIMATE_SWING_OFF,
    climate::CLIMATE_SWING_BOTH,
    climate::CLIMATE_SWING_VERTICAL,
    climate::CLIMATE_SWING_HORIZONTAL
  });
  traits.set_supported_presets({
    climate::CLIMATE_PRESET_NONE,
    climate::CLIMATE_PRESET_BOOST,
    climate::CLIMATE_PRESET_ECO
  });
  traits.set_visual_min_temperature(16.0);
  traits.set_visual_max_temperature(31.0);
  traits.set_visual_target_temperature_step(1.0);
  return traits;
}

void TCLClimate::update() {
    if (ready_to_send_set_cmd_flag) {
        ready_to_send_set_cmd_flag = false;
		set_cmd_t m_set_cmd;
		build_set_cmd(m_set_cmd);
        write_array(reinterpret_cast<uint8_t *>(&m_set_cmd), sizeof(m_set_cmd));
    } else {
        write_array(REQ_CMD, sizeof(REQ_CMD));
    }
}

int TCLClimate::read_data_line(int readch, uint8_t *buffer, int len) {
    static int pos = 0;
    static bool wait_len = false;
    static int skipch = 0;

    if (readch < 0) return -1;

    if (readch == 0xBB && skipch == 0 && !wait_len) {
        pos = 0;
        skipch = 3; // wait for length byte
        wait_len = true;
        if (pos < len) buffer[pos++] = static_cast<uint8_t>(readch);
    } else if (skipch == 0 && wait_len) {
        if (pos < len) buffer[pos++] = static_cast<uint8_t>(readch);
        skipch = readch + 1; // +1 for checksum
        wait_len = false;
    } else if (skipch > 0) {
        if (pos < len) buffer[pos++] = static_cast<uint8_t>(readch);
        if (--skipch == 0 && !wait_len) return pos;
    }
    
    return -1;
}

uint8_t TCLClimate::calculate_xor(const uint8_t *buffer, int len) {
    uint8_t xor_byte = 0;
    for (int i = 0; i < len; i++) {
        xor_byte ^= buffer[i];
    }

    return xor_byte;
}

bool TCLClimate::is_valid_xor(const uint8_t *buffer, int len) {
    if (len <= 1) {
        return false;
    }

    uint8_t xor_byte = TCLClimate::calculate_xor(buffer, len - 1);
    return xor_byte == buffer[len - 1];
}

void TCLClimate::print_hex_str(const uint8_t *buffer, int len) {
    if (len <= 0) return;
    
    char str[MAX_LINE_LENGTH * 3] = {0};
    char *pstr = str;
    
    for (int i = 0; i < len && (pstr - str) < sizeof(str) - 3; i++) {
        pstr += sprintf(pstr, "%02X ", buffer[i]);
    }
    
    ESP_LOGD("TCL", "Received: %s", str);
}

void TCLClimate::loop() {
    static uint8_t buffer[MAX_LINE_LENGTH];
	get_cmd_resp_t m_get_cmd_resp;
    
    while (available()) {
        int len = read_data_line(read(), buffer, MAX_LINE_LENGTH);
        if (len < 0) {
            continue;
        }

        print_hex_str(buffer, len);
        if (len <= sizeof(m_get_cmd_resp)) {
          ESP_LOGD("TCL", "Message too short (expected at least %d bytes, read %d)", (int) sizeof(m_get_cmd_resp) + 1,
                   len);
          continue;
        }

        memcpy(&m_get_cmd_resp, buffer, sizeof(m_get_cmd_resp));
        if (m_get_cmd_resp.header.type != 0x04) {
            ESP_LOGD("TCL", "Wrong message type (expected: 0x%02x, read: 0x%02x)", 0x04, m_get_cmd_resp.header.type);
            continue;
        }

        if (! is_valid_xor(buffer, len)) {
            ESP_LOGD("TCL", "Message checksum mismatch");
            continue;
        }

        this->is_changed = false;

        // Set mode
        if (m_get_cmd_resp.power == 0x00) {
            this->set_mode(climate::CLIMATE_MODE_OFF);
        } else {
            const auto *it = std::ranges::find_if(MODES,
                [ response_mode = m_get_cmd_resp.mode ]
                (const tcl_code_mapping<climate::ClimateMode>& x) -> bool { return response_mode == x.response; });
            
            if (it) {
                this->set_mode(it->esphome);
            }
        }

		if (m_get_cmd_resp.mute) {
            this->set_custom_fan_mode(fan_modes::FAN_MUTE);
        } else {
            const auto *it = std::ranges::find_if(
                CUSTOM_FAN_MODES,
                [ response_fan = m_get_cmd_resp.fan ]
                (const tcl_code_mapping<const char *>& x) -> bool { return response_fan == x.response; });

            if (it) {
                this->set_custom_fan_mode(it->esphome);
            }
        }

        // Set swing mode - extracted from old code
        if (m_get_cmd_resp.hswing && m_get_cmd_resp.vswing) {
            this->set_swing_mode(climate::CLIMATE_SWING_BOTH);
        } else if (!m_get_cmd_resp.hswing && !m_get_cmd_resp.vswing) {
            this->set_swing_mode(climate::CLIMATE_SWING_OFF);
        } else if (m_get_cmd_resp.vswing) {
            this->set_swing_mode(climate::CLIMATE_SWING_VERTICAL);
        } else if (m_get_cmd_resp.hswing) {
            this->set_swing_mode(climate::CLIMATE_SWING_HORIZONTAL);
        }

        // Set swing positions - extracted from old code
		{
			const auto *it1 = std::ranges::find_if(HORIZONTAL_SWING_MODES, 
				[ mode = m_get_cmd_resp.hswing_mv ]
				(const tcl_code_mapping<const char *>& x) -> bool { return mode == x.response; });
			
			if (it1) {
				set_hswing_pos(it1->esphome);
			}	

			const auto *it2 = std::ranges::find_if(HORIZONTAL_SWING_POSITIONS, 
				[ mode = m_get_cmd_resp.hswing_fix ]
				(const tcl_code_mapping<const char *>& x) -> bool { return mode == x.response; });

			if (it2) {
				set_hswing_pos(it2->esphome);
			}	

			const auto *it3 = std::ranges::find_if(VERTICAL_SWING_MODES, 
				[ mode = m_get_cmd_resp.vswing_mv ]
				(const tcl_code_mapping<const char *>& x) -> bool { return mode == x.response; });

			if (it3) {
				set_vswing_pos(it3->esphome);
			}	

			const auto *it4 = std::ranges::find_if(VERTICAL_SWING_POSITIONS, 
				[ mode = m_get_cmd_resp.vswing_fix ]
				(const tcl_code_mapping<const char *>& x) -> bool { return mode == x.response; });

			if (it4) {
				set_vswing_pos(it2->esphome);
			}	
				
		}
		
		if (m_get_cmd_resp.eco) {
			this->set_preset_(climate::CLIMATE_PRESET_ECO);
		} else if (m_get_cmd_resp.turbo) {
			this->set_preset_(climate::CLIMATE_PRESET_BOOST);
		} else {
			this->set_preset_(climate::CLIMATE_PRESET_NONE);
		}  

        // Calculate current temperature
        float curr_temp = ((static_cast<uint16_t>(buffer[17] << 8) | buffer[18]) / 374.0f - 32.0f) / 1.8f;
        this->set_current_temperature(curr_temp);
        
        this->set_target_temperature(static_cast<float>(m_get_cmd_resp.temp + 16));

        if (this->is_changed) {
            this->publish_state();
        }
    }
}

}  // namespace tcl_climate
}  // namespace esphome

// vim: set ts=4 sw=4 expandtab :

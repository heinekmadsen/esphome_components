#include "growatt_profiles.h"

#include <cstring>

namespace esphome {
namespace auto_growatt {

static const uint16_t SPH_DTCS[] = {3501, 3502, 3503, 3504, 3701, 3715, 3716, 3735};
static const uint16_t SPH_TL3_DTCS[] = {3601, 3725};

static const PointDef SPH_POINTS[] = {
  {"pv_power", "PV Power", 1, REG_INPUT, 0, 2, -1, 0, 0, 0, "W", nullptr, "power", "measurement"},
  {"pv1_voltage", "PV1 Voltage", 3, REG_INPUT, 0, 0, -1, 0, 0, 0, "V", nullptr, "voltage", "measurement"},
  {"pv1_current", "PV1 Current", 4, REG_INPUT, 0, 0, -1, 0, 0, 0, "A", nullptr, "current", "measurement"},
  {"pv1_power", "PV1 Power", 5, REG_INPUT, 0, 2, -1, 0, 0, 0, "W", nullptr, "power", "measurement"},
  {"pv2_voltage", "PV2 Voltage", 7, REG_INPUT, 0, 0, -1, 0, 0, 0, "V", nullptr, "voltage", "measurement"},
  {"pv2_current", "PV2 Current", 8, REG_INPUT, 0, 0, -1, 0, 0, 0, "A", nullptr, "current", "measurement"},
  {"pv2_power", "PV2 Power", 9, REG_INPUT, 0, 2, -1, 0, 0, 0, "W", nullptr, "power", "measurement"},
  {"grid_output_power", "Grid Output Power", 35, REG_INPUT, 0, 2, -1, 0, 0, 0, "W", nullptr, "power", "measurement"},
  {"grid_frequency", "Grid Frequency", 37, REG_INPUT, 0, 0, -2, 0, 0, 0, "Hz", nullptr, "frequency", "measurement"},
  {"grid_voltage_l1", "Grid Voltage L1", 38, REG_INPUT, 0, 0, -1, 0, 0, 0, "V", nullptr, "voltage", "measurement"},
  {"grid_output_power_l1", "Grid Output Power L1", 40, REG_INPUT, 0, 2, -1, 0, 0, 0, "W", nullptr, "power", "measurement"},
  {"output_power_percent", "Output Power Percent", 101, REG_INPUT, 0, 0, 0, 0, 0, 0, "%", nullptr, nullptr, "measurement"},
  {"inverter_temperature", "Inverter Temperature", 93, REG_INPUT, 0, 0, -1, 0, 0, 0, "°C", nullptr, "temperature", "measurement"},
  {"ipm_temperature", "IPM Temperature", 94, REG_INPUT, 0, 0, -1, 2, 0, 0, "°C", nullptr, "temperature", "measurement"},
  {"boost_temperature", "Boost Temperature", 95, REG_INPUT, 0, 0, -1, 2, 0, 0, "°C", nullptr, "temperature", "measurement"},
  {"battery_discharge_power", "Battery Discharge Power", 1009, REG_INPUT, 0, 2, -1, 0, 0, 0, "W", nullptr, "power", "measurement"},
  {"battery_charge_power", "Battery Charge Power", 1011, REG_INPUT, 0, 2, -1, 0, 0, 0, "W", nullptr, "power", "measurement"},
  {"battery_voltage", "Battery Voltage", 1013, REG_INPUT, 0, 1, -1, 0, 0, 0, "V", nullptr, "voltage", "measurement"},
  {"battery_soc", "Battery SOC", 1014, REG_INPUT, 0, 0, 0, 0, 0, 0, "%", nullptr, "battery", "measurement"},
  {"grid_import_power", "Grid Import Power", 1021, REG_INPUT, 0, 2, -1, 0, 0, 0, "W", nullptr, "power", "measurement"},
  {"grid_export_power", "Grid Export Power", 1029, REG_INPUT, 0, 2, -1, 0, 0, 0, "W", nullptr, "power", "measurement"},
  {"local_load_power", "Local Load Power", 1037, REG_INPUT, 0, 2, -1, 0, 0, 0, "W", nullptr, "power", "measurement"},
  {"eps_frequency", "EPS Frequency", 1067, REG_INPUT, 0, 1, -2, 0, 0, 0, "Hz", nullptr, "frequency", "measurement"},
  {"eps_voltage", "EPS Voltage", 1068, REG_INPUT, 0, 1, -1, 0, 0, 0, "V", nullptr, "voltage", "measurement"},
  {"eps_power", "EPS Power", 1070, REG_INPUT, 0, 2, -1, 0, 0, 0, "W", nullptr, "power", "measurement"},
  {"eps_load", "EPS Load", 1080, REG_INPUT, 0, 0, -1, 0, 0, 0, "%", nullptr, nullptr, "measurement"},
  {"ac_output_energy_today", "AC Output Energy Today", 53, REG_INPUT, 0, 2, -1, 0, 0, 0, "kWh", nullptr, "energy", "total"},
  {"ac_output_energy_total", "AC Output Energy Total", 55, REG_INPUT, 0, 2, -1, 0, 0, 0, "kWh", nullptr, "energy", "total_increasing"},
  {"pv1_energy_today", "PV1 Energy Today", 59, REG_INPUT, 0, 2, -1, 0, 0, 0, "kWh", nullptr, "energy", "total"},
  {"pv1_energy_total", "PV1 Energy Total", 61, REG_INPUT, 0, 2, -1, 0, 0, 0, "kWh", nullptr, "energy", "total_increasing"},
  {"pv2_energy_today", "PV2 Energy Today", 63, REG_INPUT, 0, 2, -1, 0, 0, 0, "kWh", nullptr, "energy", "total"},
  {"pv2_energy_total", "PV2 Energy Total", 65, REG_INPUT, 0, 2, -1, 0, 0, 0, "kWh", nullptr, "energy", "total_increasing"},
  {"pv_energy_total", "PV Energy Total", 91, REG_INPUT, 0, 2, -1, 0, 0, 0, "kWh", nullptr, "energy", "total_increasing"},
  {"energy_to_user_today", "Energy To User Today", 1044, REG_INPUT, 0, 2, -1, 0, 0, 0, "kWh", nullptr, "energy", "total"},
  {"energy_to_user_total", "Energy To User Total", 1046, REG_INPUT, 0, 2, -1, 0, 0, 0, "kWh", nullptr, "energy", "total_increasing"},
  {"energy_to_grid_today", "Energy To Grid Today", 1048, REG_INPUT, 0, 2, -1, 0, 0, 0, "kWh", nullptr, "energy", "total"},
  {"energy_to_grid_total", "Energy To Grid Total", 1050, REG_INPUT, 0, 2, -1, 0, 0, 0, "kWh", nullptr, "energy", "total_increasing"},
  {"energy_discharge_today", "Energy Discharge Today", 1052, REG_INPUT, 0, 2, -1, 0, 0, 0, "kWh", nullptr, "energy", "total"},
  {"energy_discharge_total", "Energy Discharge Total", 1054, REG_INPUT, 0, 2, -1, 0, 0, 0, "kWh", nullptr, "energy", "total_increasing"},
  {"energy_charge_today", "Energy Charge Today", 1056, REG_INPUT, 0, 2, -1, 0, 0, 0, "kWh", nullptr, "energy", "total"},
  {"energy_charge_total", "Energy Charge Total", 1058, REG_INPUT, 0, 2, -1, 0, 0, 0, "kWh", nullptr, "energy", "total_increasing"},
  {"local_load_energy_today", "Local Load Energy Today", 1060, REG_INPUT, 0, 2, -1, 0, 0, 0, "kWh", nullptr, "energy", "total"},
  {"local_load_energy_total", "Local Load Energy Total", 1062, REG_INPUT, 0, 2, -1, 0, 0, 0, "kWh", nullptr, "energy", "total_increasing"},
  {"battery_temperature", "Battery Temperature", 1040, REG_INPUT, 0, 0, 0, 0, 0, 0, "°C", nullptr, "temperature", "measurement"},
  {"bms_soc", "BMS SOC", 1086, REG_INPUT, 0, 0, 0, 4, 0, 0, "%", nullptr, "battery", "measurement"},
  {"bms_battery_voltage", "BMS Battery Voltage", 1087, REG_INPUT, 0, 0, -2, 4, 0, 0, "V", nullptr, "voltage", "measurement"},
  {"bms_battery_current", "BMS Battery Current", 1088, REG_INPUT, 0, 1, -2, 4, 0, 0, "A", nullptr, "current", "measurement"},
  {"bms_battery_temperature", "BMS Battery Temperature", 1089, REG_INPUT, 0, 0, 0, 4, 0, 0, "°C", nullptr, "temperature", "measurement"},
  {"bms_max_current", "BMS Max Current", 1090, REG_INPUT, 0, 0, -2, 6, 0, 0, "A", nullptr, "current", nullptr},
  {"bms_delta_volt", "BMS Delta Volt", 1094, REG_INPUT, 0, 0, 0, 6, 0, 0, "mV", nullptr, nullptr, "measurement"},
  {"bms_cycle_count", "BMS Cycle Count", 1095, REG_INPUT, 0, 0, 0, 6, 0, 0, nullptr, nullptr, nullptr, "total_increasing"},
  {"bms_soh", "BMS Soh", 1096, REG_INPUT, 0, 0, 0, 6, 0, 0, "%", nullptr, nullptr, "measurement"},
  {"modbus_version", "Modbus Version", 88, REG_HOLDING, 0, 0, -2, 2, 0, 0, nullptr, nullptr, nullptr, nullptr},
  {"vbat_min", "Vbat Min", 1006, REG_HOLDING, 0, 0, -2, 2, 0, 0, "V", nullptr, "voltage", nullptr},
  {"vbat_max", "Vbat Max", 1007, REG_HOLDING, 0, 0, -2, 2, 0, 0, "V", nullptr, "voltage", nullptr},
  {"pv_start_voltage", "PV Start Voltage", 17, REG_HOLDING, 0, 0, -1, 2, 0, 0, "V", nullptr, "voltage", nullptr},
  {"max_output_reactive_power", "Max Output Reactive Power", 4, REG_HOLDING, 0, 0, 0, 2, 0, 0, "%", nullptr, nullptr, nullptr},
  {"inverter_status", "Inverter Status", 0, REG_INPUT, 0, 0, 0, 0, 0, 0, nullptr, "waiting|normal|normal|fault|flash|normal_hybrid|normal_hybrid|normal_hybrid|normal_hybrid", nullptr, nullptr},
  {"inverter_mode", "Inverter Mode", 1000, REG_INPUT, 0, 0, 0, 0, 0, 0, nullptr, "waiting|self_test|reserved|sys_fault|flash|pv_bat_online|bat_online|pv_offline|bat_offline", nullptr, nullptr},
  {"derating_mode", "Derating Mode", 104, REG_INPUT, 0, 0, 0, 0, 0, 0, nullptr, "no_derating|pv_voltage|?|grid_voltage|grid_frequency|boost_temperature|inverter_temperature|control|?|overtemp_recovery", nullptr, nullptr},
  {"ct_mode", "Ct Mode", 1037, REG_HOLDING, 0, 0, 0, 0, 0, 0, nullptr, "wired_ct|wireless_ct|meter", nullptr, nullptr},
  {"fault_0", "Fault 0", 1001, REG_INPUT, 0, 0, 0, 6, 0, 0, nullptr, nullptr, nullptr, nullptr},
  {"fault_1", "Fault 1", 1002, REG_INPUT, 0, 0, 0, 6, 0, 0, nullptr, nullptr, nullptr, nullptr},
  {"fault_2", "Fault 2", 1003, REG_INPUT, 0, 0, 0, 6, 0, 0, nullptr, nullptr, nullptr, nullptr},
  {"fault_3", "Fault 3", 1004, REG_INPUT, 0, 0, 0, 6, 0, 0, nullptr, nullptr, nullptr, nullptr},
  {"fault_4", "Fault 4", 1005, REG_INPUT, 0, 0, 0, 6, 0, 0, nullptr, nullptr, nullptr, nullptr},
  {"fault_5", "Fault 5", 1006, REG_INPUT, 0, 0, 0, 6, 0, 0, nullptr, nullptr, nullptr, nullptr},
  {"fault_6", "Fault 6", 1007, REG_INPUT, 0, 0, 0, 6, 0, 0, nullptr, nullptr, nullptr, nullptr},
  {"priority_mode", "Priority Mode", 1044, REG_HOLDING, 3, 0, 0, 1, 0, 2, nullptr, "Load First|Battery First|Grid First", nullptr, nullptr},
  {"discharge_soc_min", "Discharge SOC Min", 608, REG_HOLDING, 2, 0, 0, 1, 10, 100, "%", nullptr, "battery", nullptr},
  {"max_output_active_power", "Max Output Active Power", 3, REG_HOLDING, 2, 0, 0, 1, 0, 100, "%", nullptr, nullptr, nullptr},
  {"export_limit_rate", "Export Limit Rate", 123, REG_HOLDING, 2, 0, -1, 1, 0, 100, "%", nullptr, nullptr, nullptr},
  {"grid_first_rate", "Grid First Rate", 1070, REG_HOLDING, 2, 0, 0, 1, 0, 100, "%", nullptr, nullptr, nullptr},
  {"grid_first_stop_soc", "Grid First Stop SOC", 1071, REG_HOLDING, 2, 0, 0, 1, 0, 100, "%", nullptr, "battery", nullptr},
  {"battery_first_rate", "Battery First Rate", 1090, REG_HOLDING, 2, 0, 0, 1, 0, 100, "%", nullptr, nullptr, nullptr},
  {"battery_first_stop_soc", "Battery First Stop SOC", 1091, REG_HOLDING, 2, 0, 0, 1, 0, 100, "%", nullptr, "battery", nullptr},
  {"power_state", "Power State", 0, REG_HOLDING, 4, 0, 0, 1, 0, 1, nullptr, nullptr, nullptr, nullptr},
  {"export_limit", "Export Limit", 122, REG_HOLDING, 4, 0, 0, 1, 0, 1, nullptr, nullptr, nullptr, nullptr},
  {"ac_charge", "AC Charge", 1092, REG_HOLDING, 4, 0, 0, 1, 0, 1, nullptr, nullptr, nullptr, nullptr},
  {"grid_first_1_enable", "Grid First 1 Enable", 1082, REG_HOLDING, 4, 0, 0, 1, 0, 1, nullptr, nullptr, nullptr, nullptr},
  {"grid_first_2_enable", "Grid First 2 Enable", 1085, REG_HOLDING, 4, 0, 0, 1, 0, 1, nullptr, nullptr, nullptr, nullptr},
  {"grid_first_3_enable", "Grid First 3 Enable", 1088, REG_HOLDING, 4, 0, 0, 1, 0, 1, nullptr, nullptr, nullptr, nullptr},
  {"battery_first_1_enable", "Battery First 1 Enable", 1102, REG_HOLDING, 4, 0, 0, 1, 0, 1, nullptr, nullptr, nullptr, nullptr},
  {"battery_first_2_enable", "Battery First 2 Enable", 1105, REG_HOLDING, 4, 0, 0, 1, 0, 1, nullptr, nullptr, nullptr, nullptr},
  {"battery_first_3_enable", "Battery First 3 Enable", 1108, REG_HOLDING, 4, 0, 0, 1, 0, 1, nullptr, nullptr, nullptr, nullptr},
  {"grid_first_1_start", "Grid First 1 Start", 1080, REG_HOLDING, 5, 0, 0, 1, 0, 2359, nullptr, nullptr, nullptr, nullptr},
  {"grid_first_1_stop", "Grid First 1 Stop", 1081, REG_HOLDING, 5, 0, 0, 1, 0, 2359, nullptr, nullptr, nullptr, nullptr},
  {"grid_first_2_start", "Grid First 2 Start", 1083, REG_HOLDING, 5, 0, 0, 1, 0, 2359, nullptr, nullptr, nullptr, nullptr},
  {"grid_first_2_stop", "Grid First 2 Stop", 1084, REG_HOLDING, 5, 0, 0, 1, 0, 2359, nullptr, nullptr, nullptr, nullptr},
  {"grid_first_3_start", "Grid First 3 Start", 1086, REG_HOLDING, 5, 0, 0, 1, 0, 2359, nullptr, nullptr, nullptr, nullptr},
  {"grid_first_3_stop", "Grid First 3 Stop", 1087, REG_HOLDING, 5, 0, 0, 1, 0, 2359, nullptr, nullptr, nullptr, nullptr},
  {"battery_first_1_start", "Battery First 1 Start", 1100, REG_HOLDING, 5, 0, 0, 1, 0, 2359, nullptr, nullptr, nullptr, nullptr},
  {"battery_first_1_stop", "Battery First 1 Stop", 1101, REG_HOLDING, 5, 0, 0, 1, 0, 2359, nullptr, nullptr, nullptr, nullptr},
  {"battery_first_2_start", "Battery First 2 Start", 1103, REG_HOLDING, 5, 0, 0, 1, 0, 2359, nullptr, nullptr, nullptr, nullptr},
  {"battery_first_2_stop", "Battery First 2 Stop", 1104, REG_HOLDING, 5, 0, 0, 1, 0, 2359, nullptr, nullptr, nullptr, nullptr},
  {"battery_first_3_start", "Battery First 3 Start", 1106, REG_HOLDING, 5, 0, 0, 1, 0, 2359, nullptr, nullptr, nullptr, nullptr},
  {"battery_first_3_stop", "Battery First 3 Stop", 1107, REG_HOLDING, 5, 0, 0, 1, 0, 2359, nullptr, nullptr, nullptr, nullptr},
};

static const PointDef SPH_TL3_POINTS[] = {
  {"pv_power", "PV Power", 1, REG_INPUT, 0, 2, -1, 0, 0, 0, "W", nullptr, "power", "measurement"},
  {"pv1_voltage", "PV1 Voltage", 3, REG_INPUT, 0, 0, -1, 0, 0, 0, "V", nullptr, "voltage", "measurement"},
  {"pv1_current", "PV1 Current", 4, REG_INPUT, 0, 0, -1, 0, 0, 0, "A", nullptr, "current", "measurement"},
  {"pv1_power", "PV1 Power", 5, REG_INPUT, 0, 2, -1, 0, 0, 0, "W", nullptr, "power", "measurement"},
  {"pv2_voltage", "PV2 Voltage", 7, REG_INPUT, 0, 0, -1, 0, 0, 0, "V", nullptr, "voltage", "measurement"},
  {"pv2_current", "PV2 Current", 8, REG_INPUT, 0, 0, -1, 0, 0, 0, "A", nullptr, "current", "measurement"},
  {"pv2_power", "PV2 Power", 9, REG_INPUT, 0, 2, -1, 0, 0, 0, "W", nullptr, "power", "measurement"},
  {"grid_output_power", "Grid Output Power", 35, REG_INPUT, 0, 2, -1, 0, 0, 0, "W", nullptr, "power", "measurement"},
  {"grid_frequency", "Grid Frequency", 37, REG_INPUT, 0, 0, -2, 0, 0, 0, "Hz", nullptr, "frequency", "measurement"},
  {"grid_voltage_l1", "Grid Voltage L1", 38, REG_INPUT, 0, 0, -1, 0, 0, 0, "V", nullptr, "voltage", "measurement"},
  {"grid_output_power_l1", "Grid Output Power L1", 40, REG_INPUT, 0, 2, -1, 0, 0, 0, "W", nullptr, "power", "measurement"},
  {"output_power_percent", "Output Power Percent", 101, REG_INPUT, 0, 0, 0, 0, 0, 0, "%", nullptr, nullptr, "measurement"},
  {"inverter_temperature", "Inverter Temperature", 93, REG_INPUT, 0, 0, -1, 0, 0, 0, "°C", nullptr, "temperature", "measurement"},
  {"ipm_temperature", "IPM Temperature", 94, REG_INPUT, 0, 0, -1, 2, 0, 0, "°C", nullptr, "temperature", "measurement"},
  {"boost_temperature", "Boost Temperature", 95, REG_INPUT, 0, 0, -1, 2, 0, 0, "°C", nullptr, "temperature", "measurement"},
  {"battery_discharge_power", "Battery Discharge Power", 1009, REG_INPUT, 0, 2, -1, 0, 0, 0, "W", nullptr, "power", "measurement"},
  {"battery_charge_power", "Battery Charge Power", 1011, REG_INPUT, 0, 2, -1, 0, 0, 0, "W", nullptr, "power", "measurement"},
  {"battery_voltage", "Battery Voltage", 1013, REG_INPUT, 0, 1, -1, 0, 0, 0, "V", nullptr, "voltage", "measurement"},
  {"battery_soc", "Battery SOC", 1014, REG_INPUT, 0, 0, 0, 0, 0, 0, "%", nullptr, "battery", "measurement"},
  {"grid_import_power", "Grid Import Power", 1021, REG_INPUT, 0, 2, -1, 0, 0, 0, "W", nullptr, "power", "measurement"},
  {"grid_export_power", "Grid Export Power", 1029, REG_INPUT, 0, 2, -1, 0, 0, 0, "W", nullptr, "power", "measurement"},
  {"local_load_power", "Local Load Power", 1037, REG_INPUT, 0, 2, -1, 0, 0, 0, "W", nullptr, "power", "measurement"},
  {"eps_frequency", "EPS Frequency", 1067, REG_INPUT, 0, 1, -2, 0, 0, 0, "Hz", nullptr, "frequency", "measurement"},
  {"eps_voltage", "EPS Voltage", 1068, REG_INPUT, 0, 1, -1, 0, 0, 0, "V", nullptr, "voltage", "measurement"},
  {"eps_power", "EPS Power", 1070, REG_INPUT, 0, 2, -1, 0, 0, 0, "W", nullptr, "power", "measurement"},
  {"eps_load", "EPS Load", 1080, REG_INPUT, 0, 0, -1, 0, 0, 0, "%", nullptr, nullptr, "measurement"},
  {"ac_output_energy_today", "AC Output Energy Today", 53, REG_INPUT, 0, 2, -1, 0, 0, 0, "kWh", nullptr, "energy", "total"},
  {"ac_output_energy_total", "AC Output Energy Total", 55, REG_INPUT, 0, 2, -1, 0, 0, 0, "kWh", nullptr, "energy", "total_increasing"},
  {"pv1_energy_today", "PV1 Energy Today", 59, REG_INPUT, 0, 2, -1, 0, 0, 0, "kWh", nullptr, "energy", "total"},
  {"pv1_energy_total", "PV1 Energy Total", 61, REG_INPUT, 0, 2, -1, 0, 0, 0, "kWh", nullptr, "energy", "total_increasing"},
  {"pv2_energy_today", "PV2 Energy Today", 63, REG_INPUT, 0, 2, -1, 0, 0, 0, "kWh", nullptr, "energy", "total"},
  {"pv2_energy_total", "PV2 Energy Total", 65, REG_INPUT, 0, 2, -1, 0, 0, 0, "kWh", nullptr, "energy", "total_increasing"},
  {"pv_energy_total", "PV Energy Total", 91, REG_INPUT, 0, 2, -1, 0, 0, 0, "kWh", nullptr, "energy", "total_increasing"},
  {"energy_to_user_today", "Energy To User Today", 1044, REG_INPUT, 0, 2, -1, 0, 0, 0, "kWh", nullptr, "energy", "total"},
  {"energy_to_user_total", "Energy To User Total", 1046, REG_INPUT, 0, 2, -1, 0, 0, 0, "kWh", nullptr, "energy", "total_increasing"},
  {"energy_to_grid_today", "Energy To Grid Today", 1048, REG_INPUT, 0, 2, -1, 0, 0, 0, "kWh", nullptr, "energy", "total"},
  {"energy_to_grid_total", "Energy To Grid Total", 1050, REG_INPUT, 0, 2, -1, 0, 0, 0, "kWh", nullptr, "energy", "total_increasing"},
  {"energy_discharge_today", "Energy Discharge Today", 1052, REG_INPUT, 0, 2, -1, 0, 0, 0, "kWh", nullptr, "energy", "total"},
  {"energy_discharge_total", "Energy Discharge Total", 1054, REG_INPUT, 0, 2, -1, 0, 0, 0, "kWh", nullptr, "energy", "total_increasing"},
  {"energy_charge_today", "Energy Charge Today", 1056, REG_INPUT, 0, 2, -1, 0, 0, 0, "kWh", nullptr, "energy", "total"},
  {"energy_charge_total", "Energy Charge Total", 1058, REG_INPUT, 0, 2, -1, 0, 0, 0, "kWh", nullptr, "energy", "total_increasing"},
  {"local_load_energy_today", "Local Load Energy Today", 1060, REG_INPUT, 0, 2, -1, 0, 0, 0, "kWh", nullptr, "energy", "total"},
  {"local_load_energy_total", "Local Load Energy Total", 1062, REG_INPUT, 0, 2, -1, 0, 0, 0, "kWh", nullptr, "energy", "total_increasing"},
  {"battery_temperature", "Battery Temperature", 1040, REG_INPUT, 0, 0, 0, 0, 0, 0, "°C", nullptr, "temperature", "measurement"},
  {"bms_soc", "BMS SOC", 1086, REG_INPUT, 0, 0, 0, 4, 0, 0, "%", nullptr, "battery", "measurement"},
  {"bms_battery_voltage", "BMS Battery Voltage", 1087, REG_INPUT, 0, 0, -2, 4, 0, 0, "V", nullptr, "voltage", "measurement"},
  {"bms_battery_current", "BMS Battery Current", 1088, REG_INPUT, 0, 1, -2, 4, 0, 0, "A", nullptr, "current", "measurement"},
  {"bms_battery_temperature", "BMS Battery Temperature", 1089, REG_INPUT, 0, 0, 0, 4, 0, 0, "°C", nullptr, "temperature", "measurement"},
  {"bms_max_current", "BMS Max Current", 1090, REG_INPUT, 0, 0, -2, 6, 0, 0, "A", nullptr, "current", nullptr},
  {"bms_delta_volt", "BMS Delta Volt", 1094, REG_INPUT, 0, 0, 0, 6, 0, 0, "mV", nullptr, nullptr, "measurement"},
  {"bms_cycle_count", "BMS Cycle Count", 1095, REG_INPUT, 0, 0, 0, 6, 0, 0, nullptr, nullptr, nullptr, "total_increasing"},
  {"bms_soh", "BMS Soh", 1096, REG_INPUT, 0, 0, 0, 6, 0, 0, "%", nullptr, nullptr, "measurement"},
  {"modbus_version", "Modbus Version", 88, REG_HOLDING, 0, 0, -2, 2, 0, 0, nullptr, nullptr, nullptr, nullptr},
  {"vbat_min", "Vbat Min", 1006, REG_HOLDING, 0, 0, -2, 2, 0, 0, "V", nullptr, "voltage", nullptr},
  {"vbat_max", "Vbat Max", 1007, REG_HOLDING, 0, 0, -2, 2, 0, 0, "V", nullptr, "voltage", nullptr},
  {"pv_start_voltage", "PV Start Voltage", 17, REG_HOLDING, 0, 0, -1, 2, 0, 0, "V", nullptr, "voltage", nullptr},
  {"max_output_reactive_power", "Max Output Reactive Power", 4, REG_HOLDING, 0, 0, 0, 2, 0, 0, "%", nullptr, nullptr, nullptr},
  {"grid_voltage_l2", "Grid Voltage L2", 42, REG_INPUT, 0, 0, -1, 0, 0, 0, "V", nullptr, "voltage", "measurement"},
  {"grid_output_power_l2", "Grid Output Power L2", 44, REG_INPUT, 0, 2, -1, 0, 0, 0, "W", nullptr, "power", "measurement"},
  {"grid_voltage_l3", "Grid Voltage L3", 46, REG_INPUT, 0, 0, -1, 0, 0, 0, "V", nullptr, "voltage", "measurement"},
  {"grid_output_power_l3", "Grid Output Power L3", 48, REG_INPUT, 0, 2, -1, 0, 0, 0, "W", nullptr, "power", "measurement"},
  {"grid_voltage_l1_l2", "Grid Voltage L1 L2", 50, REG_INPUT, 0, 0, -1, 4, 0, 0, "V", nullptr, "voltage", "measurement"},
  {"grid_voltage_l2_l3", "Grid Voltage L2 L3", 51, REG_INPUT, 0, 0, -1, 4, 0, 0, "V", nullptr, "voltage", "measurement"},
  {"grid_voltage_l3_l1", "Grid Voltage L3 L1", 52, REG_INPUT, 0, 0, -1, 4, 0, 0, "V", nullptr, "voltage", "measurement"},
  {"eps_voltage_l2", "EPS Voltage L2", 1072, REG_INPUT, 0, 1, -1, 4, 0, 0, "V", nullptr, "voltage", "measurement"},
  {"eps_power_l2", "EPS Power L2", 1074, REG_INPUT, 0, 2, -1, 4, 0, 0, "W", nullptr, "power", "measurement"},
  {"eps_voltage_l3", "EPS Voltage L3", 1076, REG_INPUT, 0, 1, -1, 4, 0, 0, "V", nullptr, "voltage", "measurement"},
  {"eps_power_l3", "EPS Power L3", 1078, REG_INPUT, 0, 2, -1, 4, 0, 0, "W", nullptr, "power", "measurement"},
  {"inverter_status", "Inverter Status", 0, REG_INPUT, 0, 0, 0, 0, 0, 0, nullptr, "waiting|normal|normal|fault|flash|normal_hybrid|normal_hybrid|normal_hybrid|normal_hybrid", nullptr, nullptr},
  {"inverter_mode", "Inverter Mode", 1000, REG_INPUT, 0, 0, 0, 0, 0, 0, nullptr, "waiting|self_test|reserved|sys_fault|flash|pv_bat_online|bat_online|pv_offline|bat_offline", nullptr, nullptr},
  {"derating_mode", "Derating Mode", 104, REG_INPUT, 0, 0, 0, 0, 0, 0, nullptr, "no_derating|pv_voltage|?|grid_voltage|grid_frequency|boost_temperature|inverter_temperature|control|?|overtemp_recovery", nullptr, nullptr},
  {"ct_mode", "Ct Mode", 1037, REG_HOLDING, 0, 0, 0, 0, 0, 0, nullptr, "wired_ct|wireless_ct|meter", nullptr, nullptr},
  {"fault_0", "Fault 0", 1001, REG_INPUT, 0, 0, 0, 6, 0, 0, nullptr, nullptr, nullptr, nullptr},
  {"fault_1", "Fault 1", 1002, REG_INPUT, 0, 0, 0, 6, 0, 0, nullptr, nullptr, nullptr, nullptr},
  {"fault_2", "Fault 2", 1003, REG_INPUT, 0, 0, 0, 6, 0, 0, nullptr, nullptr, nullptr, nullptr},
  {"fault_3", "Fault 3", 1004, REG_INPUT, 0, 0, 0, 6, 0, 0, nullptr, nullptr, nullptr, nullptr},
  {"fault_4", "Fault 4", 1005, REG_INPUT, 0, 0, 0, 6, 0, 0, nullptr, nullptr, nullptr, nullptr},
  {"fault_5", "Fault 5", 1006, REG_INPUT, 0, 0, 0, 6, 0, 0, nullptr, nullptr, nullptr, nullptr},
  {"fault_6", "Fault 6", 1007, REG_INPUT, 0, 0, 0, 6, 0, 0, nullptr, nullptr, nullptr, nullptr},
  {"priority_mode", "Priority Mode", 1044, REG_HOLDING, 3, 0, 0, 1, 0, 2, nullptr, "Load First|Battery First|Grid First", nullptr, nullptr},
  {"discharge_soc_min", "Discharge SOC Min", 608, REG_HOLDING, 2, 0, 0, 1, 10, 100, "%", nullptr, "battery", nullptr},
  {"max_output_active_power", "Max Output Active Power", 3, REG_HOLDING, 2, 0, 0, 1, 0, 100, "%", nullptr, nullptr, nullptr},
  {"export_limit_rate", "Export Limit Rate", 123, REG_HOLDING, 2, 0, -1, 1, 0, 100, "%", nullptr, nullptr, nullptr},
  {"grid_first_rate", "Grid First Rate", 1070, REG_HOLDING, 2, 0, 0, 1, 0, 100, "%", nullptr, nullptr, nullptr},
  {"grid_first_stop_soc", "Grid First Stop SOC", 1071, REG_HOLDING, 2, 0, 0, 1, 0, 100, "%", nullptr, "battery", nullptr},
  {"battery_first_rate", "Battery First Rate", 1090, REG_HOLDING, 2, 0, 0, 1, 0, 100, "%", nullptr, nullptr, nullptr},
  {"battery_first_stop_soc", "Battery First Stop SOC", 1091, REG_HOLDING, 2, 0, 0, 1, 0, 100, "%", nullptr, "battery", nullptr},
  {"power_state", "Power State", 0, REG_HOLDING, 4, 0, 0, 1, 0, 1, nullptr, nullptr, nullptr, nullptr},
  {"export_limit", "Export Limit", 122, REG_HOLDING, 4, 0, 0, 1, 0, 1, nullptr, nullptr, nullptr, nullptr},
  {"ac_charge", "AC Charge", 1092, REG_HOLDING, 4, 0, 0, 1, 0, 1, nullptr, nullptr, nullptr, nullptr},
  {"grid_first_1_enable", "Grid First 1 Enable", 1082, REG_HOLDING, 4, 0, 0, 1, 0, 1, nullptr, nullptr, nullptr, nullptr},
  {"grid_first_2_enable", "Grid First 2 Enable", 1085, REG_HOLDING, 4, 0, 0, 1, 0, 1, nullptr, nullptr, nullptr, nullptr},
  {"grid_first_3_enable", "Grid First 3 Enable", 1088, REG_HOLDING, 4, 0, 0, 1, 0, 1, nullptr, nullptr, nullptr, nullptr},
  {"battery_first_1_enable", "Battery First 1 Enable", 1102, REG_HOLDING, 4, 0, 0, 1, 0, 1, nullptr, nullptr, nullptr, nullptr},
  {"battery_first_2_enable", "Battery First 2 Enable", 1105, REG_HOLDING, 4, 0, 0, 1, 0, 1, nullptr, nullptr, nullptr, nullptr},
  {"battery_first_3_enable", "Battery First 3 Enable", 1108, REG_HOLDING, 4, 0, 0, 1, 0, 1, nullptr, nullptr, nullptr, nullptr},
  {"grid_first_1_start", "Grid First 1 Start", 1080, REG_HOLDING, 5, 0, 0, 1, 0, 2359, nullptr, nullptr, nullptr, nullptr},
  {"grid_first_1_stop", "Grid First 1 Stop", 1081, REG_HOLDING, 5, 0, 0, 1, 0, 2359, nullptr, nullptr, nullptr, nullptr},
  {"grid_first_2_start", "Grid First 2 Start", 1083, REG_HOLDING, 5, 0, 0, 1, 0, 2359, nullptr, nullptr, nullptr, nullptr},
  {"grid_first_2_stop", "Grid First 2 Stop", 1084, REG_HOLDING, 5, 0, 0, 1, 0, 2359, nullptr, nullptr, nullptr, nullptr},
  {"grid_first_3_start", "Grid First 3 Start", 1086, REG_HOLDING, 5, 0, 0, 1, 0, 2359, nullptr, nullptr, nullptr, nullptr},
  {"grid_first_3_stop", "Grid First 3 Stop", 1087, REG_HOLDING, 5, 0, 0, 1, 0, 2359, nullptr, nullptr, nullptr, nullptr},
  {"battery_first_1_start", "Battery First 1 Start", 1100, REG_HOLDING, 5, 0, 0, 1, 0, 2359, nullptr, nullptr, nullptr, nullptr},
  {"battery_first_1_stop", "Battery First 1 Stop", 1101, REG_HOLDING, 5, 0, 0, 1, 0, 2359, nullptr, nullptr, nullptr, nullptr},
  {"battery_first_2_start", "Battery First 2 Start", 1103, REG_HOLDING, 5, 0, 0, 1, 0, 2359, nullptr, nullptr, nullptr, nullptr},
  {"battery_first_2_stop", "Battery First 2 Stop", 1104, REG_HOLDING, 5, 0, 0, 1, 0, 2359, nullptr, nullptr, nullptr, nullptr},
  {"battery_first_3_start", "Battery First 3 Start", 1106, REG_HOLDING, 5, 0, 0, 1, 0, 2359, nullptr, nullptr, nullptr, nullptr},
  {"battery_first_3_stop", "Battery First 3 Stop", 1107, REG_HOLDING, 5, 0, 0, 1, 0, 2359, nullptr, nullptr, nullptr, nullptr},
};

static const ProfileDef PROFILES[] = {
    {"sph", "SPH 3-6 kW / SPA 3-6 kW", SPH_DTCS, sizeof(SPH_DTCS) / sizeof(SPH_DTCS[0]), SPH_POINTS,
     sizeof(SPH_POINTS) / sizeof(SPH_POINTS[0])},
    {"sph_tl3", "SPH TL3 / SPA TL3", SPH_TL3_DTCS, sizeof(SPH_TL3_DTCS) / sizeof(SPH_TL3_DTCS[0]), SPH_TL3_POINTS,
     sizeof(SPH_TL3_POINTS) / sizeof(SPH_TL3_POINTS[0])},
};

const ProfileDef *profile_for_dtc(uint16_t dtc) {
  for (const auto &profile : PROFILES) {
    for (size_t i = 0; i < profile.dtc_count; i++) {
      if (profile.dtcs[i] == dtc)
        return &profile;
    }
  }
  return nullptr;
}

const ProfileDef *profile_by_key(const char *key) {
  if (key == nullptr)
    return nullptr;
  for (const auto &profile : PROFILES) {
    if (strcmp(profile.key, key) == 0)
      return &profile;
  }
  return nullptr;
}

const ProfileDef *profile_list(size_t *count) {
  if (count != nullptr)
    *count = sizeof(PROFILES) / sizeof(PROFILES[0]);
  return PROFILES;
}

const char *profile_name(const ProfileDef *profile) { return profile == nullptr ? "unknown" : profile->name; }

const char *kind_name(uint8_t kind) {
  switch (kind) {
    case KIND_NUMBER:
      return "number";
    case KIND_SELECT:
      return "select";
    case KIND_SWITCH:
      return "switch";
    case KIND_TIME:
      return "time";
    default:
      return "sensor";
  }
}

const char *dtype_name(uint8_t dtype) {
  switch (dtype) {
    case DT_I16:
      return "i16";
    case DT_U32:
      return "u32";
    case DT_I32:
      return "i32";
    default:
      return "u16";
  }
}

}  // namespace auto_growatt
}  // namespace esphome

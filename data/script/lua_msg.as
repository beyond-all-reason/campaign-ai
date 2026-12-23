namespace LuaMsg {

/*
 * Message format:
 * "<version>|<cmd1>:<val1>;<val2>;<val3>|<cmd2>:<param1>=<val1.1>,<val1.2>,<val1.3>;<param2>=<val2>;<param3>=<val3>;"
 */
string SEP_PACKET("|");
string SEP_COMMAND(":");
string SEP_PARAM(";");
string SEP_KEY_VALUE("=");
string SEP_SUBPARAM(",");

string VERSION("1");

string SIG_PREFIX("ai_");

// Has to be same as Lua's defines
enum ELuaMsg {
	SET_AI_ACTIVE                    =   1,  // boolean
	ENABLE_UNITDEFS                  =   2,  // array of unitDefIDs
	DISABLE_UNITDEFS                 =   3,  // array of unitDefIDs
	ENABLE_UNITS_CONTROL             =   4,  // array of unitIDs
	DISABLE_UNITS_CONTROL            =   5,  // array of unitIDs
	SET_AI_STATE                     =   6,  // EAIStateParam

	SET_UNITDEF_RETREAT_HP           =  11,
	SET_FACTORY_ACTIVE               =  12,
	SET_MEX_CAP                      =  13,
	SET_ENGINE_EVENTS_ACTIVE         =  14,
	AI_UPDATE_LOOP_PARAMS            =  15,
	AI_CONSTRUCTION_PARAMS           =  16,
	AI_MILITARY_PARAMS               =  17,

	// Broadcasts and syncs start at 50
	UPDATE_CEASEFIRES                =  51,

	// Base starts at 100
	BASE_REGION_ID                   = 101,
	BASE_REGION_CANCEL               = 102,
	BASE_ADD_BUILDTASK               = 103,
	BASE_DEL_BUILDTASK               = 104,
	BASE_PLAN_CANCEL                 = 105,
	BASE_PARAMS                      = 106,
	BASE_REGION_ZONE                 = 107,
	BASE_ZONE_CANCEL                 = 108,
	BASE_REGION_SNAPSHOT             = 109,

	// Squad Request starts at 200
	SQUAD_REQUEST_ID                 = 201,
	SQUAD_REQUEST_COMPOSE            = 202,
	SQUAD_REQUEST_CANCEL             = 203,
	SQUAD_REQUEST_PARAMS             = 204,
	SQUAD_REQUEST_ASSEMBLE           = 205,
	SQUAD_REQUEST_FINISH             = 206,
	// Squad starts at 210
	SQUAD_ID                         = 211,
	SQUAD_DISBAND                    = 212,
	SQUAD_TASK                       = 213,
	SQUAD_PARAMS                     = 214,
	SQUAD_PATH_PARAMS                = 215,
	SQUAD_ESCORT                     = 216,
	SQUAD_RETREAT                    = 217,
	SQUAD_ROUTE                      = 218,
	SQUAD_PATROL                     = 219,

	// Region starts at 300
	BUILD_REGION_ID                  = 301,
	BUILD_REGION_CLEAR               = 302,
	RESERVED_REGION_ID               = 303,
	RESERVED_REGION_CLEAR            = 304,
	ALLOWED_REGION_ID                = 305,
	ALLOWED_REGION_CLEAR             = 306,
	ALLOWED_GRID_FILL                = 307,
	TRIGGER_REGION_ID                = 321,
	TRIGGER_REGION_CLEAR             = 322,
}

enum ESignal {
	BASE_PLAN_FINISHED               = 101,
	SQUAD_FINISHED                   = 201,
	SQUAD_DISBANDED                  = 202,
	SQUAD_RETREATED                  = 203,
	SQUAD_POINT_REACHED              = 204,
	REGION_ENTER                     = 301,
	REGION_EXIT                      = 302,
}

void Signal(ESignal sig, Id paramId, Id detailId = -1) {
	string msg = SIG_PREFIX + sig + SEP_COMMAND + paramId;
	if (detailId != -1)
		msg += SEP_PARAM + detailId;
	ai.CallRules(msg);
}

bool ToBool(const string& in value) {
	return value != "0";
}

}  // namespace LuaMsg

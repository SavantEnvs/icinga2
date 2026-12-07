// Shared Host/Service (+ ApiListener instance) fixture for the harnesses that act on monitored objects (apiactions, extcmd,
// livestatus). Modeled on test/livestatus-fixture.cpp: the objects are compiled from DSL and activated
// through ConfigItem once, in LLVMFuzzerInitialize. ResetObjects() puts them back after every input, so
// each input's result depends only on that input:
//   - every Downtime and Comment the input created is removed (their config files live in a private
//     scratch DataDir under $TMPDIR, made by InitObjects; removing the object deletes the file),
//   - every attribute an input changed through ModifyAttribute (enable_*, check intervals, commands,
//     custom vars, the IcingaApplication's global switches) is restored from original_attributes,
//   - every [state] field (check result, state, acknowledgement, next check, ...) is set back to the
//     value it had right after activation,
//   - all work an input queued on the global thread pool (notifications, event handlers, check-result
//     side effects posted through Utility::QueueAsyncCallback) is finished first: ThreadPool::Restart()
//     joins the pool (every queued and running job) and starts a fresh one, before and after the reset.
//     The pool has Configuration::Concurrency * 2 = 2 threads (Concurrency stays at its default of 1).
//     The per-type timers (downtime start/orphan, comment expiry, suppressed notifications) are global
//     and act on whatever objects exist; per-downtime cleanup timers look their downtime up by name
//     and do nothing once ResetObjects has removed it.
#pragma once
#include "fuzz_common.hpp"
#include "base/application.hpp"
#include "base/configobject.hpp"
#include "base/configtype.hpp"
#include "base/configuration.hpp"
#include "base/function.hpp"
#include "base/scriptframe.hpp"
#include "base/type.hpp"
#include "config/configcompiler.hpp"
#include "config/configitem.hpp"
#include "remote/apilistener.hpp"
#include "remote/configobjectutility.hpp"
#include "base/scriptglobal.hpp"
#include "icinga/comment.hpp"
#include "icinga/downtime.hpp"
#include "icinga/host.hpp"
#include "icinga/service.hpp"
#include <cstdlib>
#include <memory>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace fuzz {
using namespace icinga;

struct StateSnapshot {
	ConfigObject::Ptr Object;
	std::vector<std::pair<int, Value>> Fields;
};

inline std::vector<StateSnapshot>& Snapshots()
{
	static std::vector<StateSnapshot> s;
	return s;
}

inline void CreateFuzzObjects()
{
	String config = R"CONFIG(
object CheckCommand "dummy" {
  command = "/bin/true"
}
object EventCommand "dummy-event" {
  command = "/bin/true"
}
object NotificationCommand "dummy-notification" {
  command = "/bin/true"
}
object TimePeriod "always" {
  ranges = { monday = "00:00-24:00" }
}
object User "test-user" {
  vars.mail = "root@localhost"
}
object HostGroup "test-hosts" {
}
object ServiceGroup "test-services" {
}
object Host "test-01" {
  address = "127.0.0.1"
  check_command = "dummy"
  groups = [ "test-hosts" ]
  vars.os = "linux"
}
object Host "test-02" {
  address = "127.0.0.2"
  check_command = "dummy"
  groups = [ "test-hosts" ]
}
apply Service "svc" {
  check_command = "dummy"
  notes = "test service"
  groups = [ "test-services" ]
  vars.port = 80
  assign where match("test-*", host.name)
}
)CONFIG";
	std::unique_ptr<Expression> expr = ConfigCompiler::CompileText("<fuzz-fixture>", config);
	expr->Evaluate(*ScriptFrame::GetCurrentFrame());
}

inline std::vector<ConfigType*> FixtureTypes()
{
	std::vector<ConfigType*> types;
	for (const Type::Ptr& type : Type::GetAllTypes()) {
		auto *ctype = dynamic_cast<ConfigType *>(type.get());
		if (ctype && type->GetName() != "Downtime" && type->GetName() != "Comment")
			types.push_back(ctype);
	}
	return types;
}

inline void InitObjects()
{
	static bool done = false;
	if (done)
		return;
	done = true;

	InitIcinga();

	// Downtimes and comments are persisted as config objects of the "_api" package under DataDir.
	const char *tmp = getenv("TMPDIR");
	std::string dir = std::string((tmp && *tmp) ? tmp : "/tmp") + "/icinga2-fuzz-XXXXXX";
	if (!mkdtemp(&dir[0]))
		throw std::runtime_error("mkdtemp failed");
	Configuration::DataDir = dir;
	ConfigObjectUtility::CreateStorage();

	// The /v1/actions handlers only run inside a live ApiListener and use its wait group
	// (ApiListener::GetInstance()->GetWaitGroup()); register one the way
	// test/remote-httpserverconnection.cpp does. OnConfigLoaded sets the instance first, then loads
	// certificates; there are none here, and nothing in these harnesses uses TLS.
	ScriptGlobal::Set("NodeName", "fuzz");
	ApiListener::Ptr listener = new ApiListener();
	try {
		listener->OnConfigLoaded();
	} catch (const std::exception&) {
	}

	ConfigItem::RunWithActivationContext(new Function("CreateFuzzObjects", CreateFuzzObjects));

	for (ConfigType *ctype : FixtureTypes()) {
		for (const ConfigObject::Ptr& object : ctype->GetObjects()) {
			Type::Ptr type = object->GetReflectionType();
			StateSnapshot snap{object, {}};
			for (int i = 0; i < type->GetFieldCount(); i++) {
				if (type->GetFieldInfo(i).Attributes & FAState)
					snap.Fields.emplace_back(i, object->GetField(i));
			}
			Snapshots().push_back(std::move(snap));
		}
	}
}

inline void ResetObjects()
{
	Application::GetTP().Restart();
	for (const Downtime::Ptr& downtime : ConfigType::GetObjectsByType<Downtime>()) {
		try {
			Downtime::RemoveDowntime(downtime->GetName(), false, DowntimeRemovedByUser);
		} catch (const std::exception&) {
		}
	}
	for (const Comment::Ptr& comment : ConfigType::GetObjectsByType<Comment>()) {
		try {
			Comment::RemoveComment(comment->GetName());
		} catch (const std::exception&) {
		}
	}
	for (const StateSnapshot& snap : Snapshots()) {
		if (Dictionary::Ptr orig = snap.Object->GetOriginalAttributes()) {
			std::vector<String> keys;
			{
				ObjectLock olock(orig);
				for (const Dictionary::Pair& kv : orig)
					keys.push_back(kv.first);
			}
			for (const String& key : keys)
				snap.Object->RestoreAttribute(key);
		}
		for (const auto& field : snap.Fields)
			snap.Object->SetField(field.first, field.second, true);
	}
	Application::GetTP().Restart();
}

// ExternalCommandProcessor commands a harness may run (the registry in
// lib/icinga/externalcommandprocessor.cpp RegisterCommands(), minus PROCESS_FILE, which reads and
// deletes arbitrary files, and SHUTDOWN_PROCESS/RESTART_PROCESS, which end the process). Operators
// control the command pipe; these three are not reachable from the data a command carries.
inline bool AllowedExternalCommand(const String& name)
{
	static const std::set<String> allowed = {
		"PROCESS_HOST_CHECK_RESULT", "PROCESS_SERVICE_CHECK_RESULT", "SCHEDULE_HOST_CHECK",
		"SCHEDULE_FORCED_HOST_CHECK", "SCHEDULE_SVC_CHECK", "SCHEDULE_FORCED_SVC_CHECK", "ENABLE_HOST_CHECK",
		"DISABLE_HOST_CHECK", "ENABLE_SVC_CHECK", "DISABLE_SVC_CHECK", "SCHEDULE_FORCED_HOST_SVC_CHECKS",
		"SCHEDULE_HOST_SVC_CHECKS", "ENABLE_HOST_SVC_CHECKS", "DISABLE_HOST_SVC_CHECKS", "ACKNOWLEDGE_SVC_PROBLEM",
		"ACKNOWLEDGE_SVC_PROBLEM_EXPIRE", "REMOVE_SVC_ACKNOWLEDGEMENT", "ACKNOWLEDGE_HOST_PROBLEM",
		"ACKNOWLEDGE_HOST_PROBLEM_EXPIRE", "REMOVE_HOST_ACKNOWLEDGEMENT", "DISABLE_HOST_FLAP_DETECTION",
		"ENABLE_HOST_FLAP_DETECTION", "DISABLE_SVC_FLAP_DETECTION", "ENABLE_SVC_FLAP_DETECTION",
		"ENABLE_HOSTGROUP_SVC_CHECKS", "DISABLE_HOSTGROUP_SVC_CHECKS", "ENABLE_SERVICEGROUP_SVC_CHECKS",
		"DISABLE_SERVICEGROUP_SVC_CHECKS", "ENABLE_PASSIVE_HOST_CHECKS", "DISABLE_PASSIVE_HOST_CHECKS",
		"ENABLE_PASSIVE_SVC_CHECKS", "DISABLE_PASSIVE_SVC_CHECKS", "ENABLE_SERVICEGROUP_PASSIVE_SVC_CHECKS",
		"DISABLE_SERVICEGROUP_PASSIVE_SVC_CHECKS", "ENABLE_HOSTGROUP_PASSIVE_SVC_CHECKS",
		"DISABLE_HOSTGROUP_PASSIVE_SVC_CHECKS", "SCHEDULE_SVC_DOWNTIME", "DEL_SVC_DOWNTIME",
		"SCHEDULE_HOST_DOWNTIME", "SCHEDULE_AND_PROPAGATE_HOST_DOWNTIME",
		"SCHEDULE_AND_PROPAGATE_TRIGGERED_HOST_DOWNTIME", "DEL_HOST_DOWNTIME", "DEL_DOWNTIME_BY_HOST_NAME",
		"SCHEDULE_HOST_SVC_DOWNTIME", "SCHEDULE_HOSTGROUP_HOST_DOWNTIME", "SCHEDULE_HOSTGROUP_SVC_DOWNTIME",
		"SCHEDULE_SERVICEGROUP_HOST_DOWNTIME", "SCHEDULE_SERVICEGROUP_SVC_DOWNTIME", "ADD_HOST_COMMENT",
		"DEL_HOST_COMMENT", "ADD_SVC_COMMENT", "DEL_SVC_COMMENT", "DEL_ALL_HOST_COMMENTS", "DEL_ALL_SVC_COMMENTS",
		"SEND_CUSTOM_HOST_NOTIFICATION", "SEND_CUSTOM_SVC_NOTIFICATION", "DELAY_HOST_NOTIFICATION",
		"DELAY_SVC_NOTIFICATION", "ENABLE_HOST_NOTIFICATIONS", "DISABLE_HOST_NOTIFICATIONS",
		"ENABLE_SVC_NOTIFICATIONS", "DISABLE_SVC_NOTIFICATIONS", "ENABLE_HOST_SVC_NOTIFICATIONS",
		"DISABLE_HOST_SVC_NOTIFICATIONS", "DISABLE_HOSTGROUP_HOST_CHECKS", "DISABLE_HOSTGROUP_PASSIVE_HOST_CHECKS",
		"DISABLE_SERVICEGROUP_HOST_CHECKS", "DISABLE_SERVICEGROUP_PASSIVE_HOST_CHECKS",
		"ENABLE_HOSTGROUP_HOST_CHECKS", "ENABLE_HOSTGROUP_PASSIVE_HOST_CHECKS", "ENABLE_SERVICEGROUP_HOST_CHECKS",
		"ENABLE_SERVICEGROUP_PASSIVE_HOST_CHECKS", "ENABLE_NOTIFICATIONS", "DISABLE_NOTIFICATIONS",
		"ENABLE_FLAP_DETECTION", "DISABLE_FLAP_DETECTION", "ENABLE_EVENT_HANDLERS", "DISABLE_EVENT_HANDLERS",
		"ENABLE_PERFORMANCE_DATA", "DISABLE_PERFORMANCE_DATA", "START_EXECUTING_SVC_CHECKS",
		"STOP_EXECUTING_SVC_CHECKS", "START_EXECUTING_HOST_CHECKS", "STOP_EXECUTING_HOST_CHECKS",
		"CHANGE_NORMAL_SVC_CHECK_INTERVAL", "CHANGE_NORMAL_HOST_CHECK_INTERVAL", "CHANGE_RETRY_SVC_CHECK_INTERVAL",
		"CHANGE_RETRY_HOST_CHECK_INTERVAL", "ENABLE_HOST_EVENT_HANDLER", "DISABLE_HOST_EVENT_HANDLER",
		"ENABLE_SVC_EVENT_HANDLER", "DISABLE_SVC_EVENT_HANDLER", "CHANGE_HOST_EVENT_HANDLER",
		"CHANGE_SVC_EVENT_HANDLER", "CHANGE_HOST_CHECK_COMMAND", "CHANGE_SVC_CHECK_COMMAND",
		"CHANGE_MAX_HOST_CHECK_ATTEMPTS", "CHANGE_MAX_SVC_CHECK_ATTEMPTS", "CHANGE_HOST_CHECK_TIMEPERIOD",
		"CHANGE_SVC_CHECK_TIMEPERIOD", "CHANGE_CUSTOM_HOST_VAR", "CHANGE_CUSTOM_SVC_VAR", "CHANGE_CUSTOM_USER_VAR",
		"CHANGE_CUSTOM_CHECKCOMMAND_VAR", "CHANGE_CUSTOM_EVENTCOMMAND_VAR", "CHANGE_CUSTOM_NOTIFICATIONCOMMAND_VAR",
		"ENABLE_HOSTGROUP_HOST_NOTIFICATIONS", "ENABLE_HOSTGROUP_SVC_NOTIFICATIONS",
		"DISABLE_HOSTGROUP_HOST_NOTIFICATIONS", "DISABLE_HOSTGROUP_SVC_NOTIFICATIONS",
		"ENABLE_SERVICEGROUP_HOST_NOTIFICATIONS", "DISABLE_SERVICEGROUP_HOST_NOTIFICATIONS",
		"ENABLE_SERVICEGROUP_SVC_NOTIFICATIONS", "DISABLE_SERVICEGROUP_SVC_NOTIFICATIONS",
	};
	return allowed.count(name) > 0;
}

// The command name ExternalCommandProcessor::Execute(producer, line) dispatches on, parsed the way it
// parses it (lib/icinga/externalcommandprocessor.cpp: "[<ts>] <name>;<args>"). Empty if the line has
// no "]" or is too short, in which case Execute throws before it looks a command up.
inline String ExternalCommandName(const String& line)
{
	if (line.IsEmpty() || line[0] != '[')
		return String();
	size_t pos = line.FindFirstOf("]");
	if (pos == String::NPos)
		return String();
	String args = line.SubStr(pos + 2, String::NPos);
	std::vector<String> argv = args.Split(";");
	return argv.empty() ? String() : argv[0];
}
}

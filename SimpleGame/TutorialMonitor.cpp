#include "stdafx.h"
#include "Tutorial.h"
#include "Profiler.h"

#include <Windows.h>
#include <shellapi.h>

#include <chrono>
#include <fstream>
#include <iomanip>
#include <locale>
#include <sstream>
#include <iostream>
#include <utility>
#include <exception>

namespace
{
    std::wstring FindMonitorServer(std::wstring directory)
    {
        for (int depth = 0; depth < 8 && !directory.empty(); ++depth)
        {
            const std::wstring candidate = directory + L"\\monitoring\\server.py";
            const DWORD attributes = GetFileAttributesW(candidate.c_str());
            if (attributes != INVALID_FILE_ATTRIBUTES && !(attributes & FILE_ATTRIBUTE_DIRECTORY))
                return candidate;
            const size_t separator = directory.find_last_of(L"\\/");
            if (separator == std::wstring::npos)
                break;
            directory.resize(separator);
        }
        return {};
    }

    void OpenMonitorOnce()
    {
        static bool attempted = false;
        if (attempted)
            return;
        attempted = true;

        wchar_t path[32768] = {};
        std::wstring script;
        DWORD length = GetModuleFileNameW(nullptr, path, 32768);
        if (length > 0 && length < 32768)
        {
            std::wstring directory(path);
            directory.resize(directory.find_last_of(L"\\/"));
            script = FindMonitorServer(directory);
        }
        if (script.empty())
        {
            length = GetCurrentDirectoryW(32768, path);
            if (length > 0 && length < 32768)
                script = FindMonitorServer(path);
        }
        if (script.empty())
        {
            std::cerr << "[Monitor] monitoring/server.py not found. Run start-monitor.cmd manually.\n";
            return;
        }
        const std::wstring arguments = L"-3 \"" + script + L"\"";
        const auto result = reinterpret_cast<INT_PTR>(
            ShellExecuteW(nullptr, L"open", L"py.exe", arguments.c_str(), nullptr, SW_HIDE));
        if (result <= 32)
            std::cerr << "[Monitor] Could not start Python. Run monitoring/start-monitor.cmd manually.\n";
    }

    std::string JsonText(const std::wstring& text)
    {
        const int length =
            WideCharToMultiByte(CP_UTF8, 0, text.data(), int(text.size()), nullptr, 0, nullptr, nullptr);
        std::string utf8(size_t(length), '\0');
        if (length > 0)
            WideCharToMultiByte(
                CP_UTF8, 0, text.data(), int(text.size()), &utf8[0], length, nullptr, nullptr);

        std::ostringstream result;
        result << '"';
        for (unsigned char value : utf8)
        {
            if (value == '"' || value == '\\')
                result << '\\' << char(value);
            else if (value < 32)
                result << "\\u" << std::hex << std::setw(4) << std::setfill('0') << int(value) << std::dec;
            else
                result << char(value);
        }
        result << '"';
        return result.str();
    }

    void JsonPosition(std::ostream& output, Point location)
    {
        output << "{\"x\":" << location.x << ",\"y\":" << location.y << '}';
    }
}

struct Tutorial::MonitorSnapshot
{
    struct Npc
    {
        unsigned long long actorId = 0, partnerId = 0;
        std::wstring contentId, name, personality, workLabel, stateName, dialogue;
        std::wstring partnerName, interactionLabel;
        std::string stateId, profileId;
        Point position, home, goal;
        float health = 0, interactionSeconds = 0;
        bool active = false, walking = false, alive = false, hostile = false;
        bool hasInteraction = false, interactionTalking = false;
    };

    unsigned long long sequence = 0;
    long long unixMs = 0;
    bool villageTest = false, simulationPaused = false, villageReported = false, shortcutOpen = false;
    int mapSize = 0, quest = 0;
    int npcTotal = 0, npcAlive = 0, population = 0, hostileNpcAlive = 0, alarmed = 0;
    int monstersAlive = 0, banditsAlive = 0, questAlive = 0, animalsAlive = 0;
    std::vector<Npc> residents;
};

void Tutorial::FinishMonitorSnapshot(bool wait)
{
    if (!monitorTask.valid() ||
        (!wait && monitorTask.wait_for(std::chrono::seconds(0)) != std::future_status::ready))
        return;

    try
    {
        const auto result = monitorTask.get();
        Profiler::Get().Record(ProfileMetric::MonitorWorkerMs, result.workerMs);
        if (result.written)
            Profiler::Get().Record(ProfileMetric::MonitorBytes, double(result.bytes));
        else
            Profiler::Get().Record(ProfileMetric::MonitorWriteFailures);
    }
    catch (const std::exception&)
    {
        Profiler::Get().Record(ProfileMetric::MonitorWriteFailures);
    }
}

void Tutorial::PublishMonitorSnapshot()
{
    const auto now = std::chrono::steady_clock::now();
    if (monitorPublishedAt.time_since_epoch().count() != 0 &&
        now - monitorPublishedAt < std::chrono::seconds(1))
        return;
    monitorPublishedAt = now;
    FinishMonitorSnapshot(false);
    if (monitorTask.valid())
    {
        // Never wait for disk I/O or accumulate stale snapshots on the draw thread.
        Profiler::Get().Record(ProfileMetric::MonitorSkipped);
        return;
    }

    ProfileScope scope(ProfileMetric::MonitorCaptureMs);
    try
    {
        MonitorSnapshot snapshot;
        snapshot.sequence = ++monitorSequence;
        snapshot.unixMs = std::chrono::duration_cast<std::chrono::milliseconds>(
                              std::chrono::system_clock::now().time_since_epoch())
                              .count();
        snapshot.villageTest = villageTest;
        snapshot.simulationPaused = paused || dead || IsTutorialComplete() || resetRequested || dialog >= 0;
        snapshot.villageReported = sealQuest == SealQuest::Reported;
        snapshot.shortcutOpen = IsShortcutOpen();
        snapshot.mapSize = mapSize;
        // The monitor uses stage 2 for both restored and reported seals.
        snapshot.quest = snapshot.shortcutOpen ? 2 : sealQuest == SealQuest::Hunting ? 1 : 0;
        snapshot.residents.reserve(residents.size());

        static const char* states[] = {
            "idle", "move_route", "work", "talk", "alert", "flee", "combat", "return_home", "interact"};
        static const char* profiles[] = {
            "civilian", "trader", "guard", "timid_guard", "hunter", "bandit", "scout", "robber"};
        for (size_t i = 0; i < residents.size(); ++i)
        {
            const auto& resident = residents[i];
            if (resident.IsPendingDestroy())
                continue;

            MonitorSnapshot::Npc npc;
            const bool talking = dialog >= 0 && speaker == int(i);
            npc.actorId = resident.GetActorId();
            npc.contentId = resident.contentId.empty()
                                ? L"tutorial_npc_" + std::to_wstring(i)
                                : std::wstring(resident.contentId.begin(), resident.contentId.end());
            npc.name = resident.name;
            npc.personality = resident.personality;
            npc.workLabel = resident.workLabel;
            npc.health = resident.health;
            npc.alive = resident.health > 0;
            npc.hostile = resident.Hostile();
            npc.active = resident.IsActiveInHierarchy();
            npc.walking = resident.walking && npc.alive && !talking;
            npc.stateName = !npc.alive ? L"패배" : talking ? L"대화" : ResidentStateName(resident.state);
            npc.stateId = !npc.alive ? "defeated" : talking ? "talk" : states[size_t(resident.state)];
            npc.profileId = profiles[size_t(resident.profile)];
            npc.position = resident.GetActorLocation();
            npc.home = villageTest ? resident.home : npc.position;
            npc.goal = villageTest ? resident.goal : npc.position;
            npc.dialogue = villageTest ? ResidentSpeech(resident) : resident.line;
            const auto partner = resident.interactionPartner.lock();
            const auto peer = dynamic_cast<const Resident*>(partner.get());
            if (peer && !peer->IsPendingDestroy() && !resident.interactionLabel.empty())
            {
                npc.hasInteraction = true;
                npc.partnerId = peer->GetActorId();
                npc.partnerName = peer->name;
                npc.interactionLabel = resident.interactionLabel;
                npc.interactionTalking = resident.interactionTalking;
                npc.interactionSeconds = resident.interactionSeconds;
            }

            ++snapshot.npcTotal;
            if (npc.alive)
            {
                ++snapshot.npcAlive;
                if (npc.hostile)
                    ++snapshot.hostileNpcAlive;
                else
                {
                    ++snapshot.population;
                    if (resident.state == ResidentState::Alert || resident.state == ResidentState::Flee ||
                        resident.state == ResidentState::Combat)
                        ++snapshot.alarmed;
                }
            }
            snapshot.residents.push_back(std::move(npc));
        }
        for (const auto& enemy : enemies)
            if (!enemy.IsPendingDestroy() && enemy.hp > 0)
            {
                if (enemy.human)
                    ++snapshot.banditsAlive;
                else
                    ++snapshot.monstersAlive;
                if (enemy.questTarget)
                    ++snapshot.questAlive;
            }
        for (const auto& animal : animals)
            if (!animal.IsPendingDestroy() && animal.hp > 0)
                ++snapshot.animalsAlive;

        // Only value data crosses this boundary: no Actor handles, Tutorial pointer or GL access.
        monitorTask = std::async(std::launch::async, &Tutorial::WriteMonitorSnapshot, std::move(snapshot));
    }
    catch (const std::exception&)
    {
        Profiler::Get().Record(ProfileMetric::MonitorWriteFailures);
    }
}

Tutorial::MonitorResult Tutorial::WriteMonitorSnapshot(MonitorSnapshot snapshot)
{
    const auto started = std::chrono::steady_clock::now();
    MonitorResult result;
    const auto write = [&]() -> bool
    {
        wchar_t localData[32768] = {};
        const DWORD length = GetEnvironmentVariableW(L"LOCALAPPDATA", localData, 32768);
        if (length == 0 || length >= 32768)
        {
            return false;
        }
        std::wstring directory = std::wstring(localData) + L"\\SimpleGame";
        CreateDirectoryW(directory.c_str(), nullptr);
        directory += L"\\Monitoring";
        CreateDirectoryW(directory.c_str(), nullptr);
        const std::wstring destination = directory + L"\\state.json";
        const std::wstring temporary =
            directory + L"\\state-" + std::to_wstring(GetCurrentProcessId()) + L".tmp";

        const auto& unixMs = snapshot.unixMs;
        const auto& villageTest = snapshot.villageTest;
        const auto& mapSize = snapshot.mapSize;
        const auto& quest = snapshot.quest;
        const auto& villageReported = snapshot.villageReported;
        const auto& npcTotal = snapshot.npcTotal;
        const auto& npcAlive = snapshot.npcAlive;
        const auto& hostileNpcAlive = snapshot.hostileNpcAlive;
        const auto& monstersAlive = snapshot.monstersAlive;
        const auto& banditsAlive = snapshot.banditsAlive;
        const auto& questAlive = snapshot.questAlive;
        const auto& animalsAlive = snapshot.animalsAlive;
        const auto& population = snapshot.population;
        const auto& alarmed = snapshot.alarmed;
        const auto& residents = snapshot.residents;

        std::ostringstream output;
        output.imbue(std::locale::classic());
        output << std::fixed << std::setprecision(2)
               << "{\"schema_version\":1,\"message_type\":\"world_snapshot\",\"sequence\":"
               << snapshot.sequence << ",\"updated_at_unix_ms\":" << unixMs
               << ",\"process_id\":" << GetCurrentProcessId() << ",\"scene\":\""
               << (villageTest ? "village_test" : "tutorial") << "\",\"map_size\":" << mapSize
               << ",\"simulation_paused\":" << (snapshot.simulationPaused ? "true" : "false")
               << ",\"quest_stage\":" << quest
               << ",\"quest_reported\":" << (villageReported ? "true" : "false")
               << ",\"counts\":{\"npc_total\":" << npcTotal << ",\"npc_alive\":" << npcAlive
               << ",\"hostile_npc_alive\":" << hostileNpcAlive << ",\"monsters_alive\":" << monstersAlive
               << ",\"bandits_alive\":" << banditsAlive
               << ",\"combat_units_alive\":" << monstersAlive + banditsAlive + hostileNpcAlive
               << ",\"quest_targets_alive\":" << questAlive << ",\"wildlife_alive\":" << animalsAlive
               << "},\"villages\":[{\"id\":\"solnaegol\",\"name\":" << JsonText(L"솔내골")
               << ",\"population\":" << population << ",\"alarmed_residents\":" << alarmed << ",\"mood\":"
               << JsonText(alarmed > 0  ? L"경계와 불안"
                           : snapshot.shortcutOpen ? L"안도와 복구 준비"
                                        : L"실종과 봉인 훼손에 대한 불안")
               << ",\"tendency\":" << JsonText(L"생업 유지 · 공동체 보호 · 산길 경계")
               << ",\"assessment_source\":"
               << JsonText(L"분위기: NPC·의뢰 집계 / 성향: 설정 / 소문: 의뢰 단계별 서사") << ",\"rumors\":["
               << JsonText(snapshot.shortcutOpen ? L"장승의 봉인이 복구되어 산길 왕래를 준비한다."
                                      : L"장승 부적이 뜯긴 뒤 요괴가 내려온다고 한다.")
               << ','
               << JsonText(villageTest ? L"윤재가 돌아와 물길을 돌보고 있다."
                                       : L"산길에서 사람이 남긴 흔적이 보인다고 한다.")
               << ','
               << JsonText(villageTest ? L"외곽 산적과 물자 중개인의 행태를 조심해야 한다."
                                       : L"숲의 붉은 기운은 요괴 공격의 전조라고 한다.")
               << "]}],\"npcs\":[";

        bool first = true;
        for (size_t i = 0; i < residents.size(); ++i)
        {
            const auto& resident = residents[i];
            if (!first)
                output << ',';
            first = false;
            output << "{\"actor_id\":" << resident.actorId
                   << ",\"content_id\":" << JsonText(resident.contentId)
                   << ",\"name\":" << JsonText(resident.name)
                   << ",\"village_id\":" << (resident.hostile ? "null" : "\"solnaegol\"")
                   << ",\"personality\":" << JsonText(resident.personality)
                   << ",\"work\":" << JsonText(resident.workLabel)
                   << ",\"state\":" << JsonText(resident.stateName) << ",\"state_id\":\"" << resident.stateId
                   << "\",\"behavior_profile\":\"" << resident.profileId << '"'
                   << ",\"active\":" << (resident.active ? "true" : "false")
                   << ",\"walking\":" << (resident.walking ? "true" : "false")
                   << ",\"alive\":" << (resident.alive ? "true" : "false")
                   << ",\"hostile\":" << (resident.hostile ? "true" : "false")
                   << ",\"health\":" << resident.health << ",\"position\":";
            JsonPosition(output, resident.position);
            output << ",\"home\":";
            JsonPosition(output, resident.home);
            output << ",\"goal\":";
            JsonPosition(output, resident.goal);
            output << ",\"interaction\":";
            if (resident.hasInteraction)
                output << "{\"partner_actor_id\":" << resident.partnerId
                       << ",\"partner_name\":" << JsonText(resident.partnerName)
                       << ",\"label\":" << JsonText(resident.interactionLabel) << ",\"phase\":\""
                       << (resident.interactionTalking ? "talking" : "approaching")
                       << "\",\"remaining_seconds\":" << resident.interactionSeconds << '}';
            else
                output << "null";
            output << ",\"dialogue\":" << JsonText(resident.dialogue) << '}';
        }
        output << "]}";
        const std::string json = output.str();
        bool written = false;
        {
            std::ofstream file(temporary.c_str(), std::ios::binary | std::ios::trunc);
            if (file)
            {
                file.write(json.data(), std::streamsize(json.size()));
                file.flush();
                written = bool(file);
            }
        }
        if (!written || !MoveFileExW(temporary.c_str(), destination.c_str(), MOVEFILE_REPLACE_EXISTING))
        {
            DeleteFileW(temporary.c_str());
            return false;
        }
        result.bytes = json.size();
        return true;
    };

    try
    {
        result.written = write();
        if (result.written)
            OpenMonitorOnce();
    }
    catch (const std::exception&)
    {
        // A worker failure must not terminate the game or access the single-threaded profiler.
    }
    result.workerMs =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
    return result;
}

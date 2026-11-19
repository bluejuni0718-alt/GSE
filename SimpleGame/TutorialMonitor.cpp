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

void Tutorial::PublishMonitorSnapshot()
{
    const auto now = std::chrono::steady_clock::now();
    if (monitorPublishedAt.time_since_epoch().count() != 0 &&
        now - monitorPublishedAt < std::chrono::seconds(1))
        return;
    monitorPublishedAt = now;
    ProfileScope scope(ProfileMetric::MonitorSnapshotMs);

    wchar_t localData[32768] = {};
    const DWORD length = GetEnvironmentVariableW(L"LOCALAPPDATA", localData, 32768);
    if (length == 0 || length >= 32768)
    {
        Profiler::Get().Record(ProfileMetric::MonitorWriteFailures);
        return;
    }
    std::wstring directory = std::wstring(localData) + L"\\SimpleGame";
    CreateDirectoryW(directory.c_str(), nullptr);
    directory += L"\\Monitoring";
    CreateDirectoryW(directory.c_str(), nullptr);
    const std::wstring destination = directory + L"\\state.json";
    const std::wstring temporary = directory + L"\\state-" + std::to_wstring(GetCurrentProcessId()) + L".tmp";

    int npcTotal = 0, npcAlive = 0, population = 0, hostileNpcAlive = 0, alarmed = 0;
    int monstersAlive = 0, banditsAlive = 0, questAlive = 0, animalsAlive = 0;
    for (const auto& resident : residents)
    {
        if (resident.IsPendingDestroy())
            continue;
        ++npcTotal;
        if (resident.health <= 0)
            continue;
        ++npcAlive;
        if (resident.Hostile())
            ++hostileNpcAlive;
        else
        {
            ++population;
            if (resident.state == ResidentState::Alert || resident.state == ResidentState::Flee ||
                resident.state == ResidentState::Combat)
                ++alarmed;
        }
    }
    for (const auto& enemy : enemies)
        if (!enemy.IsPendingDestroy() && enemy.hp > 0)
        {
            if (enemy.human)
                ++banditsAlive;
            else
                ++monstersAlive;
            if (enemy.questTarget)
                ++questAlive;
        }
    for (const auto& animal : animals)
        if (!animal.IsPendingDestroy() && animal.hp > 0)
            ++animalsAlive;

    const auto unixMs = std::chrono::duration_cast<std::chrono::milliseconds>(
                            std::chrono::system_clock::now().time_since_epoch())
                            .count();
    std::ostringstream output;
    output.imbue(std::locale::classic());
    output << std::fixed << std::setprecision(2)
           << "{\"schema_version\":1,\"message_type\":\"world_snapshot\",\"sequence\":" << ++monitorSequence
           << ",\"updated_at_unix_ms\":" << unixMs << ",\"process_id\":" << GetCurrentProcessId()
           << ",\"scene\":\"" << (villageTest ? "village_test" : "tutorial") << "\",\"map_size\":" << mapSize
           << ",\"simulation_paused\":"
           << (paused || dead || complete || resetRequested || dialog >= 0 ? "true" : "false")
           << ",\"quest_stage\":" << quest << ",\"quest_reported\":" << (villageReported ? "true" : "false")
           << ",\"counts\":{\"npc_total\":" << npcTotal << ",\"npc_alive\":" << npcAlive
           << ",\"hostile_npc_alive\":" << hostileNpcAlive << ",\"monsters_alive\":" << monstersAlive
           << ",\"bandits_alive\":" << banditsAlive
           << ",\"combat_units_alive\":" << monstersAlive + banditsAlive + hostileNpcAlive
           << ",\"quest_targets_alive\":" << questAlive << ",\"wildlife_alive\":" << animalsAlive
           << "},\"villages\":[{\"id\":\"solnaegol\",\"name\":" << JsonText(L"솔내골")
           << ",\"population\":" << population << ",\"alarmed_residents\":" << alarmed << ",\"mood\":"
           << JsonText(alarmed > 0  ? L"경계와 불안"
                       : quest >= 2 ? L"안도와 복구 준비"
                                    : L"실종과 봉인 훼손에 대한 불안")
           << ",\"tendency\":" << JsonText(L"생업 유지 · 공동체 보호 · 산길 경계")
           << ",\"assessment_source\":"
           << JsonText(L"분위기: NPC·의뢰 집계 / 성향: 설정 / 소문: 의뢰 단계별 서사") << ",\"rumors\":["
           << JsonText(quest >= 2 ? L"장승의 봉인이 복구되어 산길 왕래를 준비한다."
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
        if (resident.IsPendingDestroy())
            continue;
        if (!first)
            output << ',';
        first = false;
        const bool talking = dialog >= 0 && speaker == int(i);
        const bool alive = resident.health > 0;
        const std::wstring state = !alive ? L"패배" : talking ? L"대화" : ResidentStateName(resident.state);
        static const char* states[] = {
            "idle", "move_route", "work", "talk", "alert", "flee", "combat", "return_home", "interact"};
        static const char* profiles[] = {
            "civilian", "trader", "guard", "timid_guard", "hunter", "bandit", "scout", "robber"};
        output << "{\"actor_id\":" << resident.GetActorId() << ",\"content_id\":"
               << JsonText(resident.contentId.empty()
                               ? L"tutorial_npc_" + std::to_wstring(i)
                               : std::wstring(resident.contentId.begin(), resident.contentId.end()))
               << ",\"name\":" << JsonText(resident.name)
               << ",\"village_id\":" << (resident.Hostile() ? "null" : "\"solnaegol\"")
               << ",\"personality\":" << JsonText(resident.personality)
               << ",\"work\":" << JsonText(resident.workLabel) << ",\"state\":" << JsonText(state)
               << ",\"state_id\":\""
               << (!alive    ? "defeated"
                   : talking ? "talk"
                             : states[size_t(resident.state)])
               << "\",\"behavior_profile\":\"" << profiles[size_t(resident.profile)] << '"'
               << ",\"active\":" << (resident.IsActiveInHierarchy() ? "true" : "false")
               << ",\"walking\":" << (resident.walking && alive && !talking ? "true" : "false")
               << ",\"alive\":" << (alive ? "true" : "false")
               << ",\"hostile\":" << (resident.Hostile() ? "true" : "false")
               << ",\"health\":" << resident.health << ",\"position\":";
        JsonPosition(output, resident.GetActorLocation());
        output << ",\"home\":";
        JsonPosition(output, villageTest ? resident.home : resident.GetActorLocation());
        output << ",\"goal\":";
        JsonPosition(output, villageTest ? resident.goal : resident.GetActorLocation());
        const auto partner = resident.interactionPartner.lock();
        const auto peer = dynamic_cast<const Resident*>(partner.get());
        output << ",\"interaction\":";
        if (peer && !peer->IsPendingDestroy() && !resident.interactionLabel.empty())
            output << "{\"partner_actor_id\":" << peer->GetActorId()
                   << ",\"partner_name\":" << JsonText(peer->name)
                   << ",\"label\":" << JsonText(resident.interactionLabel) << ",\"phase\":\""
                   << (resident.interactionTalking ? "talking" : "approaching")
                   << "\",\"remaining_seconds\":" << resident.interactionSeconds << '}';
        else
            output << "null";
        output << ",\"dialogue\":" << JsonText(villageTest ? ResidentSpeech(resident) : resident.line) << '}';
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
        Profiler::Get().Record(ProfileMetric::MonitorWriteFailures);
        return;
    }
    Profiler::Get().Record(ProfileMetric::MonitorBytes, double(json.size()));
    OpenMonitorOnce();
}

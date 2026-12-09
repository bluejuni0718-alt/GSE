#pragma once

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <fstream>
#include <string>
#include <iostream>
#include <locale>
#include <sstream>

// Fixed metric identifiers keep hot-path recording allocation-free.
enum class ProfileMetric
{
    UpdateMs,
    DrawCpuMs,
    SwapMs,
    GpuMs,
    TickMs,
    HierarchyRebuildMs,
    CullSortMs,
    ObstaclesMs,
    NavigationMs,
    TerrainBuildMs,
    TextRasterMs,
    TimerLateMs,
    ClampedMs,
    DrawCalls,
    Vertices,
    UploadBytes,
    TextureSwitches,
    TextHits,
    TextMisses,
    TextEvictions,
    HierarchyRebuilds,
    ActorsTotal,
    ActorsVisible,
    ActorsTicked,
    ObstacleRebuilds,
    NavigationRebuilds,
    NavigationVisited,
    TerrainHits,
    TerrainMisses,
    TerrainChunks,
    GpuQuerySkipped,
    LogWriteMs,
    NpcAiMs,
    NpcPathMs,
    NpcUpdates,
    NpcRepaths,
    VillageResidents,
    VillageEnemies,
    MonitorSnapshotMs,
    MonitorBytes,
    MonitorWriteFailures,
    NpcInteractionMs,
    NpcInteractionsStarted,
    NpcInteractionsCompleted,
    NpcInteractionsCancelled,
    NpcInteractionPairs,
    AnimationSprites,
    AnimationFallbacks,
    AnimationTextureBytes,
    MonitorCaptureMs,
    MonitorWorkerMs,
    MonitorSkipped,
    SpatialSyncMs,
    SpatialUpdates,
    SpatialCells,
    RenderCandidates,
    TerrainPrewarmMs,
    TerrainPrewarmed,
    TerrainTextureBinds,
    StreamStorageResets,
    Count
};

class Profiler
{
public:
    using Clock = std::chrono::steady_clock;

    static Profiler& Get()
    {
        static Profiler instance;
        return instance;
    }

    void Record(ProfileMetric metric, double value = 1)
    {
        auto& sample = metrics[static_cast<size_t>(metric)];
        ++sample.count;
        sample.sum += value;
        sample.maximum = std::max(sample.maximum, value);
    }

    void SetScene(const char* name)
    {
        scene = name;
    }

    // Two bounded files per session; the console remains usable if file I/O fails.
    void StartSession(const std::string& id, const std::wstring& directory, const char* gpuName)
    {
        session = id;
        gpu = gpuName ? gpuName : "unknown";
        logPrefix = directory + L"performance-" + std::wstring(id.begin(), id.end());
        OpenLog();
    }

    void SetViewport(int width, int height)
    {
        viewportWidth = width;
        viewportHeight = height;
    }

    void FinishFrame(std::uint64_t drawCalls)
    {
        const auto now = Clock::now();
        if (!started)
        {
            started = true;
            previous = now;
            metrics = {};
            return;
        }

        const double ms = std::chrono::duration<double, std::milli>(now - previous).count();
        previous = now;
        if (ms <= 0)
            return;

        elapsedMs += ms;
        ++frames;
        minFrameMs = std::min(minFrameMs, ms);
        maxFrameMs = std::max(maxFrameMs, ms);
        if (ms > 1000.0 / 60.0)
            ++overBudget;
        if (ms > 50)
            ++hitches;
        // Bounded histogram, 0.25 ms bins; last bin includes longer frames.
        ++frameHistogram[std::min(size_t(ms * 4), frameHistogram.size() - 1)];
        Record(ProfileMetric::DrawCalls, double(drawCalls));
        if (elapsedMs < 1000)
            return;

        static const char* names[] = {"cpu_update_ms",
                                      "cpu_draw_submit_ms",
                                      "swap_call_ms",
                                      "gpu_render_ms",
                                      "cpu_actor_tick_ms",
                                      "cpu_hierarchy_rebuild_ms",
                                      "cpu_cull_sort_ms",
                                      "cpu_obstacle_sync_ms",
                                      "cpu_navigation_ms",
                                      "cpu_terrain_build_ms",
                                      "cpu_text_raster_ms",
                                      "timer_lateness_ms",
                                      "simulation_clamped_ms",
                                      "draw_calls",
                                      "submitted_vertices",
                                      "buffer_upload_bytes",
                                      "texture_switches",
                                      "text_cache_hits",
                                      "text_cache_misses",
                                      "text_cache_evictions",
                                      "hierarchy_rebuilds",
                                      "actors_total",
                                      "actors_visible",
                                      "actors_ticked",
                                      "obstacle_rebuilds",
                                      "navigation_rebuilds",
                                      "navigation_visited_cells",
                                      "terrain_cache_hits",
                                      "terrain_cache_misses",
                                      "terrain_chunks_drawn",
                                      "gpu_query_skipped",
                                      "cpu_profile_log_write_ms",
                                      "cpu_npc_ai_ms",
                                      "cpu_npc_path_ms",
                                      "npc_updates",
                                      "npc_repaths",
                                      "village_residents_alive",
                                      "village_enemies_alive",
                                      "cpu_monitor_snapshot_ms",
                                      "monitor_snapshot_bytes",
                                      "monitor_write_failures",
                                      "cpu_npc_interaction_ms",
                                      "npc_interactions_started",
                                      "npc_interactions_completed",
                                      "npc_interactions_cancelled",
                                      "npc_interaction_pairs",
                                      "animation_sprites_drawn",
                                      "animation_fallbacks",
                                      "animation_resident_texture_bytes",
                                      "cpu_monitor_capture_ms",
                                      "monitor_worker_elapsed_ms",
                                      "monitor_publish_skipped",
                                      "cpu_render_spatial_sync_ms",
                                      "render_spatial_actor_updates",
                                      "render_spatial_cells_queried",
                                      "render_candidate_actors",
                                      "cpu_terrain_prewarm_ms",
                                      "terrain_chunks_prewarmed",
                                      "terrain_texture_binds",
                                      "stream_buffer_storage_resets"};
        static_assert(sizeof(names) / sizeof(names[0]) == size_t(ProfileMetric::Count),
                      "Every metric needs a stable log name");

        std::uint64_t accumulated = 0;
        size_t percentileBin = 0;
        for (; percentileBin < frameHistogram.size() - 1; ++percentileBin)
        {
            accumulated += frameHistogram[percentileBin];
            if (accumulated >= (frames * 95 + 99) / 100)
                break;
        }

        const auto logStart = Clock::now();
        const auto unixMs = std::chrono::duration_cast<std::chrono::milliseconds>(
                                std::chrono::system_clock::now().time_since_epoch())
                                .count();
        std::ostringstream output;
        output.imbue(std::locale::classic());
        output << std::fixed << std::setprecision(3)
               << "{\"event\":\"performance_window\",\"schema_version\":2,\"sequence\":" << ++sequence
               << ",\"window_end_unix_ms\":" << unixMs << ",\"scene\":\"" << scene << "\",\"build\":\""
#ifdef _DEBUG
               << "debug"
#else
               << "release"
#endif
               << "\",\"target_fps\":60,\"window_ms\":" << elapsedMs << ",\"frames\":" << frames
               << ",\"fps_avg\":" << frames * 1000.0 / elapsedMs << ",\"fps_max\":" << 1000.0 / minFrameMs
               << ",\"frame_ms_avg\":" << elapsedMs / frames << ",\"frame_ms_max\":" << maxFrameMs
               << ",\"frame_ms_p95_approx\":" << (percentileBin + 1) * .25 << ",\"frame_p95_overflow\":"
               << (percentileBin == frameHistogram.size() - 1 ? "true" : "false")
               << ",\"frames_over_16_667ms\":" << overBudget << ",\"frames_over_50ms\":" << hitches
               << ",\"metrics\":{";

        for (size_t i = 0; i < metrics.size(); ++i)
        {
            const auto& sample = metrics[i];
            if (i)
                output << ',';
            output << '\"' << names[i] << "\":{\"samples\":" << sample.count << ",\"sum\":" << sample.sum
                   << ",\"mean\":" << (sample.count ? sample.sum / sample.count : 0)
                   << ",\"max\":" << sample.maximum << ",\"per_frame\":" << sample.sum / frames << '}';
        }
        output << "},\"session_id\":\"" << session << "\",\"gpu\":\"" << Escape(gpu)
               << "\",\"viewport_width\":" << viewportWidth << ",\"viewport_height\":" << viewportHeight
               << ",\"process_bits\":" << sizeof(void*) * 8
               << ",\"log_file_enabled\":" << (log.is_open() ? "true" : "false") << '}';
        const auto line = output.str();
        const auto& calls = metrics[static_cast<size_t>(ProfileMetric::DrawCalls)];
        std::ostringstream summary;
        summary.imbue(std::locale::classic());
        summary << std::fixed << std::setprecision(1) << "[Performance / last " << elapsedMs / 1000.0
                << "s] FPS avg=" << frames * 1000.0 / elapsedMs << " max=" << 1000.0 / minFrameMs
                << " | Draw calls/frame avg=" << calls.sum / frames
                << " max=" << static_cast<std::uint64_t>(calls.maximum);
        std::cout << summary.str() << std::endl;
        if (log.is_open())
        {
            log << line << '\n';
            log.flush();
            if (!log)
                log.close();
            else
            {
                logBytes += line.size() + 1;
                if (logBytes >= 8 * 1024 * 1024)
                {
                    logIndex = 1 - logIndex;
                    OpenLog();
                }
            }
        }

        metrics = {};
        frameHistogram = {};
        frames = overBudget = hitches = 0;
        elapsedMs = maxFrameMs = 0;
        minFrameMs = 1e30;
        // Logging belongs to the next frame interval; expose its observer cost.
        Record(ProfileMetric::LogWriteMs,
               std::chrono::duration<double, std::milli>(Clock::now() - logStart).count());
    }

private:
    static std::string Escape(const std::string& text)
    {
        std::string result;
        for (unsigned char c : text)
        {
            if (c == '\\' || c == '"')
                result += '\\';
            if (c >= 32)
                result += char(c);
        }
        return result;
    }

    void OpenLog()
    {
        if (log.is_open())
            log.close();
        log.clear();
        const auto path = logPrefix + L"-" + std::to_wstring(logIndex) + L".jsonl";
        log.open(path.c_str(), std::ios::out | std::ios::trunc | std::ios::binary);
        logBytes = 0;
    }

    std::ofstream log;
    std::wstring logPrefix;
    std::string session = "unknown", gpu = "unknown";
    size_t logBytes = 0;
    int logIndex = 0, viewportWidth = 0, viewportHeight = 0;

    struct Sample
    {
        std::uint64_t count = 0;
        double sum = 0, maximum = 0;
    };

    std::array<Sample, size_t(ProfileMetric::Count)> metrics{};
    std::array<std::uint64_t, 4000> frameHistogram{};
    Clock::time_point previous;
    const char* scene = "unknown";
    bool started = false;
    std::uint64_t frames = 0, overBudget = 0, hitches = 0, sequence = 0;
    double elapsedMs = 0, minFrameMs = 1e30, maxFrameMs = 0;
};

class ProfileScope
{
public:
    explicit ProfileScope(ProfileMetric value) : metric(value), start(Profiler::Clock::now())
    {
    }

    ~ProfileScope()
    {
        Profiler::Get().Record(
            metric, std::chrono::duration<double, std::milli>(Profiler::Clock::now() - start).count());
    }

    ProfileScope(const ProfileScope&) = delete;
    ProfileScope& operator=(const ProfileScope&) = delete;

private:
    ProfileMetric metric;
    Profiler::Clock::time_point start;
};

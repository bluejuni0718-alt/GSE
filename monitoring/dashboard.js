"use strict";

const ui = id => document.getElementById(id);
let latest = null;
let receivedAt = 0;

function element(tag, text, className)
{
    const node = document.createElement(tag);
    if (text !== undefined)
        node.textContent = String(text);
    if (className)
        node.className = className;
    return node;
}

function options(id, values)
{
    const select = ui(id);
    const previous = select.value;
    const first = select.options[0].cloneNode(true);
    select.replaceChildren(first);
    for (const [value, label] of values)
    {
        const option = element("option", label);
        option.value = value;
        select.append(option);
    }
    select.value = values.some(([ value ]) => value === previous) ? previous : "";
}

function position(value)
{
    return value && Number.isFinite(value.x) && Number.isFinite(value.y)
               ? `${value.x.toFixed(1)}, ${value.y.toFixed(1)}`
               : "—";
}

function renderNpcs()
{
    if (!latest)
        return;
    const search = ui("search").value.trim().toLocaleLowerCase();
    const village = ui("village-filter").value;
    const state = ui("state-filter").value;
    const side = ui("side-filter").value;
    const names = new Map(latest.villages.map(v => [v.id, v.name]));
    const visible = latest.npcs.filter(
        n => (!search ||
              [ n.name, n.personality, n.work, n.content_id ].join(" ").toLocaleLowerCase().includes(
                  search)) &&
             (!village || (n.village_id || "outside") === village) && (!state || n.state === state) &&
             (!side || (side === "defeated"  ? !n.alive
                        : side === "hostile" ? n.hostile
                                             : !n.hostile)));
    const rows = visible.map(n => {
        const row = element("tr");
        const name = element("td");
        name.append(
            element("strong", n.name),
            element("small", `${names.get(n.village_id) || "외곽 거점"} · ${n.hostile ? "적대" : "비적대"}`),
            element("small", n.content_id));
        const status = element("td");
        const badgeClass = !n.alive                                       ? "badge defeated"
                           : [ "경계", "피신", "전투" ].includes(n.state) ? "badge danger"
                                                                          : "badge";
        status.append(element("span", n.state, badgeClass));
        if (n.interaction)
            status.append(element("small",
                                  `${n.interaction.label} · ${n.interaction.partner_name} · ${
                                      n.interaction.phase === "talking"
                                          ? "대화"
                                          : "접근"} ${n.interaction.remaining_seconds.toFixed(1)}초`));
        if (n.active === false)
            status.append(element("small", "비활성"));
        const work = element("td", n.personality || "—");
        work.append(element("small", n.work || "—"));
        const location = element("td", position(n.position));
        location.append(element("small", `목표 ${position(n.goal)}`));
        row.append(
            name, status, work, element("td", `${n.health} / 100`), location, element("td", n.dialogue));
        return row;
    });
    ui("npc-body").replaceChildren(...rows);
    ui("npc-summary").textContent = `${visible.length}명 표시 / 전체 ${latest.npcs.length}명`;
    ui("empty").hidden = visible.length > 0;
}

function render(snapshot)
{
    latest = snapshot;
    const c = snapshot.counts;
    const metrics = [
        [ "전체 NPC", c.npc_total ],
        [ "생존 NPC", c.npc_alive ],
        [ "요괴", c.monsters_alive ],
        [ "일반 산적", c.bandits_alive ],
        [ "고유 적대 NPC", c.hostile_npc_alive ],
        [ "야생 짐승", c.wildlife_alive ]
    ];
    ui("metrics").replaceChildren(...metrics.map(([ name, count ]) => {
        const card = element("div", undefined, "metric");
        card.append(element("strong", count), element("span", name));
        return card;
    }));
    ui("villages").replaceChildren(...snapshot.villages.map(v => {
        const card = element("article", undefined, "village");
        card.append(element("span", `인구 ${v.population}명`, "population"),
                    element("h3", v.name),
                    element("p", `분위기 · ${v.mood}`),
                    element("p", `성향 · ${v.tendency}`),
                    element("p", `위험 반응 중인 주민 · ${v.alarmed_residents}명`));
        const list = element("ul");
        list.append(...v.rumors.map(rumor => element("li", rumor)));
        card.append(list, element("small", v.assessment_source));
        return card;
    }));
    options("village-filter", [...snapshot.villages.map(v => [v.id, v.name]), [ "outside", "외곽 거점" ] ]);
    options("state-filter", [...new Set(snapshot.npcs.map(n => n.state)) ].sort().map(s => [s, s]));
    renderNpcs();
    ui("json").textContent = JSON.stringify(snapshot, null, 2);
    ui("metadata").textContent = `장면 ${snapshot.scene} · 맵 ${snapshot.map_size}×${
        snapshot.map_size} · 프로세스 ${snapshot.process_id} · 메시지 ${snapshot.sequence}`;
    ui("download").disabled = false;
}

function connection()
{
    const age = latest ? Date.now() - latest.updated_at_unix_ms : Infinity;
    const fresh = age < 5000 && Date.now() - receivedAt < 5000;
    ui("connection").textContent = fresh    ? "● 연결됨"
                                   : latest ? "● 수신 지연 / 게임 종료"
                                            : "● 게임 상태 대기 중";
    ui("connection").className = fresh ? "live" : "";
    ui("timestamp").textContent =
        latest ? `게임 갱신 ${new Date(latest.updated_at_unix_ms).toLocaleTimeString("ko-KR")} · ${
                     Math.max(0, Math.floor(age / 1000))}초 전`
               : "초당 1회 JSON 수신";
    ui("notice").textContent =
        !latest ? "게임을 실행하면 현황이 표시됩니다. 모니터는 마을 테스트와 튜토리얼을 지원합니다."
        : !fresh ? "최신 게임 상태를 받지 못했습니다. 아래에는 마지막 수신 상태를 유지합니다."
        : latest.simulation_paused
            ? "게임이 일시정지·대화·메뉴 상태입니다. 마지막 시뮬레이션 상태를 계속 관측합니다."
            : `실시간 관측 중 · 전투 가능 적 ${latest.counts.combat_units_alive} · 의뢰 대상 생존 ${
                  latest.counts.quest_targets_alive}`;
}

async function poll()
{
    const controller = new AbortController();
    const timeout = setTimeout(() => controller.abort(), 3000);
    try
    {
        const response = await fetch("/api/state", {cache : "no-store", signal : controller.signal});
        if (!response.ok)
            throw new Error(`HTTP ${response.status}`);
        const snapshot = await response.json();
        if (snapshot.schema_version !== 1 || snapshot.message_type !== "world_snapshot" ||
            !Array.isArray(snapshot.npcs) || !Array.isArray(snapshot.villages) || !snapshot.counts ||
            !Number.isFinite(snapshot.updated_at_unix_ms))
            throw new Error("지원하지 않는 JSON 메시지");
        receivedAt = Date.now();
        if (!latest || snapshot.sequence !== latest.sequence || snapshot.process_id !== latest.process_id)
            render(snapshot);
    }
    catch (_error)
    {
        receivedAt = 0;
    }
    finally
    {
        clearTimeout(timeout);
        connection();
        setTimeout(poll, 1000);
    }
}

for (const id of ["search", "village-filter", "state-filter", "side-filter"])
    ui(id).addEventListener("input", renderNpcs);
ui("download").addEventListener("click", () => {
    if (!latest)
        return;
    const url =
        URL.createObjectURL(new Blob([ JSON.stringify(latest, null, 2) ], {type : "application/json"}));
    const link = element("a");
    link.href = url;
    link.download = `world-state-${latest.sequence}.json`;
    link.click();
    setTimeout(() => URL.revokeObjectURL(url), 1000);
});
if (location.protocol === "file:")
{
    ui("notice").textContent =
        "start-monitor.cmd를 실행하면 로컬 서버와 모니터 화면이 열립니다. HTML을 직접 열면 게임 JSON을 자동 수신할 수 없습니다.";
}
else
{
    poll();
}

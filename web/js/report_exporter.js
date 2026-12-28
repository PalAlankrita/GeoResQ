/**
 * Incident & Permanent Solution Brief Exporter.
 * Supports Markdown (.md), structured JSON (.json), and Printable PDF (window.print()).
 */

function formatTimestampTag() {
    const d = new Date();
    const pad = (n) => String(n).padStart(2, "0");
    return `${d.getFullYear()}${pad(d.getMonth() + 1)}${pad(d.getDate())}_${pad(d.getHours())}${pad(d.getMinutes())}${pad(d.getSeconds())}`;
}

function triggerDownload(filename, content, mimeType) {
    const blob = new Blob([content], { type: mimeType });
    const url = URL.createObjectURL(blob);
    const a = document.createElement("a");
    a.href = url;
    a.download = filename;
    document.body.appendChild(a);
    a.click();
    a.remove();
    setTimeout(() => URL.revokeObjectURL(url), 1000);
}

export function buildBriefPayload(state) {
    const { scenario, simState, guardStats, quarantineVault, defensePlan, benchmarkResult } = state;
    return {
        generated_at: new Date().toISOString(),
        disclaimer: "SYNTHETIC CORRIDOR DATA · PRODUCTION ENGINE (Paschim Bardhaman Simulation)",
        scenario,
        summary: {
            corridor_resilience_index: Number((simState?.corridor_resilience_index ?? 100).toFixed(2)),
            operational_count: simState?.operational_count ?? 0,
            degraded_count: simState?.degraded_count ?? 0,
            failed_count: simState?.failed_count ?? 0,
            population_impacted: Math.round(simState?.population_impacted ?? 0)
        },
        city_summaries: simState?.city_summaries ?? [],
        top_spofs: simState?.top_spofs ?? [],
        telemetry_guard: {
            ...guardStats,
            quarantined_packets: quarantineVault ?? []
        },
        recommended_defense_plan: defensePlan ?? null,
        permanent_blueprints: simState?.permanent_blueprints ?? [],
        benchmark: benchmarkResult ?? null
    };
}

export function exportMarkdownBrief(state) {
    const payload = buildBriefPayload(state);
    const lines = [
        "# GeoResQ — Incident & Permanent Solution Brief",
        "",
        `> **Notice:** \`${payload.disclaimer}\``,
        `> **Generated:** ${payload.generated_at}`,
        "",
        "## 1. Active Scenario & Corridor Summary",
        `- **City Scope:** ${payload.scenario.city_filter}`,
        `- **River Surge:** ${payload.scenario.river_surge_m.toFixed(1)} m`,
        `- **Earthquake Magnitude:** ${payload.scenario.earthquake_mw.toFixed(1)} Mw (Epicenter ${payload.scenario.epicenter_lat.toFixed(4)}°N, ${payload.scenario.epicenter_lon.toFixed(4)}°E)`,
        `- **Simulation Horizon:** ${payload.scenario.horizon_hours} hours`,
        `- **Corridor Resilience Index:** **${payload.summary.corridor_resilience_index} / 100**`,
        `- **Asset Status:** ${payload.summary.operational_count} Operational · ${payload.summary.degraded_count} Degraded · ${payload.summary.failed_count} Failed`,
        `- **Estimated Service Population Impacted:** ${payload.summary.population_impacted.toLocaleString()}`,
        "",
        "## 2. City-by-City Impact Breakdown",
        "| City | Resilience | Operational | Degraded | Failed | Population Impacted |",
        "| :--- | :---: | :---: | :---: | :---: | |"
    ];

    for (const c of payload.city_summaries) {
        lines.push(`| ${c.city} | ${c.resilience_index.toFixed(1)} | ${c.operational_count} | ${c.degraded_count} | ${c.failed_count} | ${Math.round(c.population_impacted).toLocaleString()} |`);
    }

    lines.push("", "## 3. Top Single Points of Failure (SPOFs)");
    if (payload.top_spofs.length === 0) {
        lines.push("- No active SPOF nodes remaining under current parameters.");
    } else {
        for (const s of payload.top_spofs) {
            lines.push(`- **${s.name}** (${s.sector} · ${s.city}) — Resilience Drop: -${s.resilience_drop.toFixed(2)}, Extra Pop Impacted: ${Math.round(s.extra_population_impacted).toLocaleString()}, Downstream Reach: ${s.downstream_affected_count}`);
        }
    }

    lines.push("", "## 4. Telemetry Guard Quarantine Log");
    lines.push(`- **Guardrail State:** ${payload.telemetry_guard.guardrail_enabled ? "ENABLED (Protected)" : "BYPASSED (Unprotected AI)"}`);
    lines.push(`- **Total Evaluated:** ${payload.telemetry_guard.total_evaluated} · **Quarantined:** ${payload.telemetry_guard.quarantined_count}`);
    for (const q of payload.telemetry_guard.quarantined_packets.slice(0, 10)) {
        lines.push(`- Packet #${q.packet_id} on **${q.node_id}** (${q.city}): \`${q.reason}\` · Trust ${(q.trust_score * 100).toFixed(0)}%`);
    }

    lines.push("", "## 5. Emergency Defense Plan (₹5 Crore Budget Optimizer)");
    if (payload.recommended_defense_plan?.recommendations?.length) {
        const dp = payload.recommended_defense_plan;
        lines.push(`- **Allocated Cost:** ₹${dp.total_cost_lakhs.toFixed(0)} Lakhs / ₹${dp.budget_lakhs.toFixed(0)} Lakhs`);
        lines.push(`- **Resilience Lift:** ${dp.baseline_resilience.toFixed(1)} → **${dp.optimized_resilience.toFixed(1)}**`);
        lines.push(`- **Population Protected:** **${Math.round(dp.total_population_protected).toLocaleString()}**`);
        for (const r of dp.recommendations) {
            lines.push(`- **${r.type}** on **${r.node_name}** (${r.city}) — ₹${r.cost_lakhs.toFixed(0)}L · Protects ${Math.round(r.delta_population_protected).toLocaleString()}`);
        }
    } else {
        lines.push("- Run Auto-Optimize Defense to compute emergency ₹5 Crore allocation.");
    }

    lines.push("", "## 6. Permanent Engineering & Cyber-Security Solutions");
    if (payload.permanent_blueprints.length === 0) {
        lines.push("- All corridor assets currently nominal.");
    } else {
        for (const bp of payload.permanent_blueprints) {
            lines.push(`- **[${bp.priority}] ${bp.title}** (*${bp.category}*): ${bp.summary} (Targets: ${bp.target_node_ids.join(", ")})`);
        }
    }

    triggerDownload(`georesq_incident_brief_${formatTimestampTag()}.md`, lines.join("\n"), "text/markdown;charset=utf-8");
}

export function exportJsonBrief(state) {
    const payload = buildBriefPayload(state);
    triggerDownload(
        `georesq_incident_brief_${formatTimestampTag()}.json`,
        JSON.stringify(payload, null, 2),
        "application/json;charset=utf-8"
    );
}

export function exportPdfBrief(state) {
    const payload = buildBriefPayload(state);
    const area = document.getElementById("print-brief-area");
    if (area) {
        area.innerHTML = `
            <h1>GeoResQ — Incident & Permanent Solution Brief</h1>
            <p><strong>${payload.disclaimer}</strong> | Generated: ${payload.generated_at}</p>
            <p><strong>Resilience Index:</strong> ${payload.summary.corridor_resilience_index}/100 |
               <strong>Operational:</strong> ${payload.summary.operational_count} |
               <strong>Degraded:</strong> ${payload.summary.degraded_count} |
               <strong>Failed:</strong> ${payload.summary.failed_count} |
               <strong>Population Impacted:</strong> ${payload.summary.population_impacted.toLocaleString()}</p>
            <h2>Recommended Defense Plan (₹5 Crore Budget)</h2>
            <ul>${(payload.recommended_defense_plan?.recommendations || []).map((r) => `<li><strong>${r.type}</strong> on ${r.node_name} (${r.city}) — ₹${r.cost_lakhs}L</li>`).join("") || "<li>None computed</li>"}</ul>
            <h2>Permanent Engineering & Cyber-Security Blueprints</h2>
            <ul>${payload.permanent_blueprints.map((b) => `<li><strong>[${b.priority}] ${b.title}</strong>: ${b.summary}</li>`).join("") || "<li>Nominal</li>"}</ul>
        `;
    }
    window.print();
}

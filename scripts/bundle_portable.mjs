/**
 * Bundles the entire GeoResQ dashboard (HTML5, CSS3, MapLibre GL JS, embedded Paschim Bardhaman
 * GeoJSON/telemetry, single-file C++20 WASM, and application modules) into one double-clickable
 * zero-server portable HTML file: dist/GeoResQ_Portable.html.
 */
import { execFileSync } from "node:child_process";
import fs from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";

const __dirname = path.dirname(fileURLToPath(import.meta.url));
const repoRoot = path.resolve(__dirname, "..");

const MODULE_ORDER = [
    "data_adapter.js",
    "js_benchmark.js",
    "wasm_bridge.js",
    "telemetry_simulator.js",
    "map_fallback_canvas.js",
    "map_controller.js",
    "report_exporter.js",
    "app.js"
];

function readUtf8(relPath) {
    return fs.readFileSync(path.join(repoRoot, relPath), "utf8");
}

function ensurePortableWasm() {
    const portableWasmPath = path.join(repoRoot, "dist/.tmp/georesq_portable_wasm.js");
    if (fs.existsSync(portableWasmPath)) {
        return portableWasmPath;
    }
    console.log("[bundle_portable] dist/.tmp/georesq_portable_wasm.js missing; invoking scripts/build_wasm.ps1...");
    execFileSync(
        "powershell",
        ["-ExecutionPolicy", "Bypass", "-File", path.join(repoRoot, "scripts/build_wasm.ps1")],
        { cwd: repoRoot, stdio: "inherit" }
    );
    if (!fs.existsSync(portableWasmPath)) {
        throw new Error("Failed to generate dist/.tmp/georesq_portable_wasm.js");
    }
    return portableWasmPath;
}

function escapeScriptClose(text) {
    return text.replace(/<\/script/gi, "<\\/script");
}

function escapeStyleClose(text) {
    return text.replace(/<\/style/gi, "<\\/style");
}

function transformEsModuleToFactory(filename, sourceCode) {
    const normalized = sourceCode.replace(/\r\n/g, "\n");
    const exportedNames = [];

    let body = normalized
        .replace(
            /^import\s*\{([^}]+)\}\s*from\s*"(\.\/[^"]+)";\s*$/gm,
            (_, specifiers, target) => `const {${specifiers}} = __require("${target}");`
        )
        .replace(/\bimport\.meta\.url\b/g, "window.location.href")
        .replace(
            /^export\s+((?:async\s+)?function|class|const|let|var)\s+([A-Za-z_$][A-Za-z0-9_$]*)/gm,
            (_, decl, name) => {
                exportedNames.push(name);
                return `${decl} ${name}`;
            }
        );

    if (/^\s*(import|export)\b/m.test(body)) {
        const match = body.match(/^\s*(import|export)\b.*$/m);
        throw new Error(`Unsupported ES module syntax in ${filename}: ${match ? match[0] : "unknown"}`);
    }

    const exportAssignments = exportedNames
        .map((name) => `        __exports.${name} = ${name};`)
        .join("\n");

    return `    __factories["./${filename}"] = function (__require, __exports) {\n${body}\n${exportAssignments}\n    };`;
}

function buildBundledAppJs() {
    const factoryBlocks = MODULE_ORDER.map((filename) => {
        const raw = readUtf8(`web/js/${filename}`);
        return transformEsModuleToFactory(filename, raw);
    });

    return `(function () {
    "use strict";
    const __factories = {};
    const __cache = {};
    function __require(id) {
        if (__cache[id]) {
            return __cache[id];
        }
        const factory = __factories[id];
        if (!factory) {
            throw new Error("Missing bundled module: " + id);
        }
        const exports = {};
        __cache[id] = exports;
        factory(__require, exports);
        return exports;
    }

${factoryBlocks.join("\n\n")}

    __require("./app.js");
})();`;
}

function main() {
    const portableWasmPath = ensurePortableWasm();
    const portableWasmJs = escapeScriptClose(fs.readFileSync(portableWasmPath, "utf8"));

    const embeddedData = {
        corridor_context: JSON.parse(readUtf8("web/data/corridor_context.geojson")),
        flood_zones: JSON.parse(readUtf8("web/data/flood_zones.geojson")),
        infrastructure_nodes: JSON.parse(readUtf8("web/data/infrastructure_nodes.geojson")),
        dependency_edges: JSON.parse(readUtf8("web/data/dependency_edges.geojson")),
        sample_telemetry_feed: JSON.parse(readUtf8("web/data/sample_telemetry_feed.json"))
    };
    const embeddedDataJson = JSON.stringify(embeddedData).replace(/<\//g, "<\\/");

    const maplibreCss = escapeStyleClose(readUtf8("web/vendor/maplibre/maplibre-gl.css"));
    const stylesCss = escapeStyleClose(readUtf8("web/styles.css"));
    const maplibreJs = escapeScriptClose(readUtf8("web/vendor/maplibre/maplibre-gl.js"));
    const bundledAppJs = escapeScriptClose(buildBundledAppJs());

    const templateHtml = readUtf8("web/index.html");
    const replacements = [
        [
            '<link rel="stylesheet" href="./vendor/maplibre/maplibre-gl.css" />',
            `<style>\n${maplibreCss}\n</style>`
        ],
        [
            '<link rel="stylesheet" href="./styles.css" />',
            `<style>\n${stylesCss}\n</style>`
        ],
        [
            '<script src="./vendor/maplibre/maplibre-gl.js"></script>',
            `<script>\n${maplibreJs}\n</script>`
        ],
        [
            '<script type="module" src="./js/app.js"></script>',
            [
                `<script>\nwindow.__GEORESQ_EMBEDDED_DATA__ = ${embeddedDataJson};\n</script>`,
                `<script>\n${portableWasmJs}\n</script>`,
                `<script>\n${bundledAppJs}\n</script>`
            ].join("\n    ")
        ]
    ];

    let outputHtml = templateHtml;
    for (const [needle, replacement] of replacements) {
        if (!outputHtml.includes(needle)) {
            throw new Error(`Expected tag not found in web/index.html: ${needle}`);
        }
        outputHtml = outputHtml.replace(needle, () => replacement);
    }

    const outDir = path.join(repoRoot, "dist");
    fs.mkdirSync(outDir, { recursive: true });
    const outPath = path.join(outDir, "GeoResQ_Portable.html");
    fs.writeFileSync(outPath, outputHtml, "utf8");

    const sizeKB = (Buffer.byteLength(outputHtml, "utf8") / 1024).toFixed(1);
    console.log(`[DONE] Built standalone zero-server portable app: ${outPath} (${sizeKB} KB)`);
}

main();

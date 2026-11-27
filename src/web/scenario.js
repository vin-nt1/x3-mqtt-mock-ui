"use strict";

// The browser handles editing. The Edge supplies every value in the confirmed column.
const panel = document.getElementById("settings");
const statusLine = document.getElementById("edit-status");
const controls = Array.from(panel.querySelectorAll("select,input"));
const doorButtons = document.querySelectorAll(".actor button");
const drafts = new Map();
let state = {ready: false};
let flight = null;
let notice = "";
let polling = false;
let timer;

let sendingAction = false;
let lastTelemetry = "";
const vehiclePanel = document.getElementById("vehicle");

// Keep the vehicle and shutter mounted even when a different door state arrives.
function renderTelemetry(html) {
    if (html === lastTelemetry) return;
    const template = document.createElement("template");
    template.innerHTML = html;
    const next = template.content;
    for (const selector of [".hero", ".drawing"]) {
        const current = vehiclePanel.querySelector(selector);
        const updated = next.querySelector(selector);
        if (current.className !== updated.className) current.className = updated.className;
    }
    for (const selector of [".signal", ".herobottom", ".heronote", ".source", ".metrics", ".notice", ".door-feedback", ".journal ol"]) {
        const current = vehiclePanel.querySelector(selector);
        const updated = next.querySelector(selector);
        if (!current.isEqualNode(updated)) current.replaceWith(updated.cloneNode(true));
    }
    lastTelemetry = html;
}

for (const button of doorButtons) {
    const form = button.form;
    form.addEventListener("submit", async event => {
        event.preventDefault();
        if (button.disabled || sendingAction) return;
        sendingAction = true;
        notice = "";
        paint();
        try {
            const body = new URLSearchParams({key: panel.dataset.key, a: button.value});
            const reply = await fetch(form.action, {
                method: "POST", headers: {"Content-Type": "application/x-www-form-urlencoded", "Accept": "application/json"}, body
            });
            if (!reply.ok) throw new Error("action");
            const {result} = await reply.json();
            if (result === "/version") notice = "Ubuntu Edge를 같은 버전으로 업데이트하세요.";
            else if (result === "/busy") notice = "이전 요청 처리 중입니다. 잠시 후 다시 누르세요.";
            else if (result !== "/live") notice = "차량 연결을 확인하세요.";
            else state.busy = true;
        } catch (error) {
            notice = "요청 결과를 확인할 수 없습니다. 차량 상태를 확인하세요.";
        } finally {
            sendingAction = false;
            paint();
            schedule(0);
        }
    });
}

function readInput(control) {
    if (control.tagName === "SELECT") return control.value;
    if (!control.validity.valid || !Number.isFinite(control.valueAsNumber)) return null;
    return String(control.valueAsNumber);
}

function wireValue(value) {
    if (typeof value === "boolean") return value ? "1" : "0";
    return String(value);
}

function paint() {
    let invalid = false;
    for (const control of controls) {
        const key = control.name;
        const draft = drafts.get(key);
        const pending = !!draft || (flight && flight.key === key);
        const row = control.closest("tr");
        const cell = row.querySelector(".confirmed");
        row.toggleAttribute("data-pending", !!pending);
        const bad = !!draft && draft.value === null;
        invalid = invalid || bad;
        control.setAttribute("aria-invalid", String(bad));
        control.disabled = !state.ready;
        if (!state.ready) {
            cell.textContent = "—";
            continue;
        }
        const value = wireValue(state.values[key]);
        if (control.tagName === "SELECT") {
            cell.textContent = Array.from(control.options).find(option => option.value === value).textContent;
        } else {
            cell.textContent = value;
        }
        if (!pending && readInput(control) !== value) control.value = value;
    }
    for (const button of doorButtons) button.disabled = !state.ready || state.busy || sendingAction || !!flight || drafts.size > 0;
    statusLine.textContent = !state.ready ? "Edge 연결 대기 · 적용값 미확인"
        : invalid ? "숫자와 입력 범위를 확인하세요. Esc를 누르면 적용값으로 돌아갑니다."
        : flight || drafts.size ? "변경 중 · Edge 적용값을 확인하고 있습니다."
        : notice || "선택하거나 숫자를 입력하면 자동으로 반영됩니다.";
}

function schedule(delay) {
    clearTimeout(timer);
    timer = setTimeout(cycle, delay);
}

function edited(control) {
    if (!state.ready) return;
    notice = "";
    drafts.set(control.name, {
        value: readInput(control),
        due: Date.now() + (control.tagName === "SELECT" ? 0 : 300)
    });
    paint();
    schedule(0);
}

for (const control of controls) {
    control.addEventListener(control.tagName === "SELECT" ? "change" : "input", () => edited(control));
    control.addEventListener("keydown", event => {
        if (event.key === "Escape") {
            drafts.delete(control.name);
            if (state.ready) control.value = wireValue(state.values[control.name]);
            paint();
        }
    });
}

async function cycle() {
    if (polling) return;
    polling = true;
    try {
        const response = await fetch("/scenario/state", {cache: "no-store"});
        if (!response.ok) throw new Error("status");
        const latest = await response.json();
        if (!latest.ready || (state.ready && latest.boot !== state.boot)) {
            drafts.clear();
            flight = null;
            notice = "Edge 상태를 다시 읽었습니다.";
        }
        state = latest;
        vehiclePanel.classList.remove("link-unknown");
        renderTelemetry(latest.telemetry);
        if (flight && !state.busy) {
            if (wireValue(state.values[flight.key]) === flight.value) {
                flight = null;
            } else if (Date.now() - flight.sent > 750) {
                flight = null;
                notice = "변경을 확인하지 못했습니다. Edge 적용값을 확인한 뒤 다시 조정하세요.";
            }
        }
        if (state.ready && !state.busy && !flight) {
            for (const [key, draft] of drafts) {
                if (draft.value === null || Date.now() < draft.due) continue;
                if (wireValue(state.values[key]) === draft.value) {
                    drafts.delete(key);
                    continue;
                }
                const body = new URLSearchParams({key: panel.dataset.key, boot: state.boot, field: key, value: draft.value});
                const reply = await fetch("/scenario/edit", {
                    method: "POST", headers: {"Content-Type": "application/x-www-form-urlencoded"}, body
                });
                if (reply.status === 429) break;
                if (drafts.get(key) === draft) drafts.delete(key); // A newer edit may have arrived during the POST.
                if (reply.status === 202) {
                    flight = {key, value: draft.value, sent: Date.now()};
                } else if (reply.status === 409 || reply.status === 503) {
                    drafts.clear();
                    state = {ready: false};
                    notice = "Edge 연결을 확인한 뒤 다시 조정하세요.";
                } else {
                    notice = "변경이 거절됐습니다. 입력값을 확인하세요.";
                }
                break;
            }
        }
    } catch (error) {
        state = {ready: false};
        drafts.clear();
        flight = null;
        vehiclePanel.classList.add("link-unknown");
        notice = "연결이 복구됐습니다. 적용값을 확인하세요.";
    } finally {
        polling = false;
        paint();
        schedule(flight || drafts.size || state.busy ? 90 : 1000);
    }
}

cycle();

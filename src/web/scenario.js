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

const diagPanel = document.getElementById("diagnostic-live");
const requestButton = document.getElementById("request-remote");
const dialog = document.getElementById("confirm-remote");
const httpError = document.getElementById("http-error");
const actionError = document.getElementById("action-error");
let confirmation = null;
let lastDiagnostics = "";

function selectView() {
    const diagnostics = location.hash === "#diagnostics";
    document.getElementById("desk").hidden = diagnostics;
    document.getElementById("diagnostics").hidden = !diagnostics;
    document.body.classList.toggle("night", diagnostics);
    for (const link of document.querySelectorAll(".mast nav a")) {
        if (link.hash === (diagnostics ? "#diagnostics" : "#desk")) link.setAttribute("aria-current", "page");
        else link.removeAttribute("aria-current");
    }
    if (diagnostics || location.hash === "#desk") window.scrollTo(0, 0);
}
window.addEventListener("hashchange", selectView);
selectView();

// Patch readouts only. Polls do not remount action buttons, the dialog or the 13 editors.
function patchReadouts(container, html) {
    const template = document.createElement("template");
    template.innerHTML = html;
    for (const updated of template.content.querySelectorAll("[data-update]")) {
        const current = container.querySelector('[data-update="' + updated.dataset.update + '"]');
        if (!current.isEqualNode(updated)) current.replaceWith(updated);
    }
}
function renderReadouts(latest) {
    if (latest.telemetry !== lastTelemetry) {
        patchReadouts(vehiclePanel, latest.telemetry);
        lastTelemetry = latest.telemetry;
    }
    if (latest.diagnostics !== lastDiagnostics) {
        patchReadouts(diagPanel, latest.diagnostics);
        lastDiagnostics = latest.diagnostics;
    }
}
function actionBlocked() {
    return !state.ready || state.busy || sendingAction || !!flight || drafts.size > 0;
}
function currentIntent() {
    return vehiclePanel.querySelector(".ops-state").dataset;
}
function confirmable() {
    const intent = currentIntent();
    return confirmation && !actionBlocked() && intent.allowed === "yes" &&
        intent.intent === confirmation.action && state.boot === confirmation.boot;
}
requestButton.addEventListener("click", () => {
    if (requestButton.disabled) return;
    confirmation = {action: currentIntent().intent, boot: state.boot};
    document.getElementById("confirm-title").textContent = confirmation.action === "staff-open"
        ? "1번 적재함을 열까요?" : "1번 적재함을 닫을까요?";
    dialog.returnValue = "cancel";
    dialog.showModal();
});
dialog.addEventListener("close", () => {
    if (dialog.returnValue === "confirm" && confirmable()) sendAction(confirmation.action);
    confirmation = null;
});

async function sendAction(action) {
    if (actionBlocked()) return;
    sendingAction = true;
    notice = "";
    actionError.hidden = true;
    paint();
    try {
        const body = new URLSearchParams({key: panel.dataset.key, a: action});
        const reply = await fetch("/action", {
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
        if (notice) {
            actionError.textContent = notice;
            actionError.hidden = false;
        }
        paint();
        schedule(0);
    }
}
for (const button of doorButtons) {
    button.form.addEventListener("submit", event => {
        event.preventDefault();
        if (!button.disabled) sendAction(button.value);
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
    const blocked = actionBlocked();
    for (const button of doorButtons) button.disabled = blocked;
    const intent = currentIntent();
    requestButton.disabled = blocked || intent.allowed !== "yes";
    requestButton.textContent = intent.intent === "staff-close" ? "원격 닫기 요청" : "원격 열기 요청";
    if (dialog.open && !confirmable()) dialog.close("cancel");
    statusLine.textContent = !state.ready ? "Edge 연결 대기 · 적용값 미확인"
        : invalid ? "숫자와 입력 범위를 확인하세요. Esc를 누르면 적용값으로 돌아갑니다."
        : flight || drafts.size ? "변경 중 · Edge 적용값을 확인하고 있습니다."
        : notice;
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
        httpError.hidden = true;
        document.body.classList.remove("disconnected");
        renderReadouts(latest);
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
        httpError.hidden = false;
        document.body.classList.add("disconnected");
        notice = "연결이 복구됐습니다. 적용값을 확인하세요.";
    } finally {
        polling = false;
        paint();
        const pose = vehiclePanel.querySelector("[data-pose]").dataset.pose;
        const moving = state.ready && (pose === "OPENING" || pose === "CLOSING");
        schedule(flight || drafts.size || state.busy || moving ? 90 : 1000);
    }
}

cycle();

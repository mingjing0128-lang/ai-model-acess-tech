// ============================================================
// 配置
// ============================================================
const API_BASE_URL = 'http://192.168.100.238:8080';

// 全局状态
let currentSessionId = null;
let currentModel = null;
let sessions = [];
let models = [];
let selectedModel = null;

// DOM 元素
const $ = id => document.getElementById(id);
const el = {
    newChatBtn: $('newChatBtn'),
    welcomeNewChatBtn: $('welcomeNewChatBtn'),
    sessionList: $('sessionList'),
    welcomeScreen: $('welcomeScreen'),
    chatInterface: $('chatInterface'),
    messagesContainer: $('messagesContainer'),
    messageInput: $('messageInput'),
    sendBtn: $('sendBtn'),
    charCount: $('charCount'),
    modelModal: $('modelModal'),
    modelGrid: $('modelGrid'),
    closeModal: $('closeModal'),
    cancelBtn: $('cancelBtn'),
    confirmBtn: $('confirmBtn'),
    loadingOverlay: $('loadingOverlay'),
};

// ============================================================
// 初始化
// ============================================================
document.addEventListener('DOMContentLoaded', () => {
    initApp();
    setupEvents();
});

function initApp() {
    marked.setOptions({
        breaks: true,
        gfm: true,
        highlight: (code, lang) => {
            if (lang && hljs.getLanguage(lang)) return hljs.highlight(code, { language: lang }).value;
            return hljs.highlightAuto(code).value;
        }
    });
    loadSessions();
    loadModels();
}

// ============================================================
// 事件绑定
// ============================================================
function setupEvents() {
    el.newChatBtn.addEventListener('click', showModelModal);
    el.welcomeNewChatBtn.addEventListener('click', showModelModal);
    el.messageInput.addEventListener('input', updateCharCount);
    el.messageInput.addEventListener('keydown', e => {
        if (e.key === 'Enter' && !e.shiftKey) { e.preventDefault(); sendMessage(); }
    });
    el.sendBtn.addEventListener('click', sendMessage);
    el.closeModal.addEventListener('click', hideModelModal);
    el.cancelBtn.addEventListener('click', hideModelModal);
    el.confirmBtn.addEventListener('click', createNewSession);
    el.modelModal.addEventListener('click', e => { if (e.target === el.modelModal) hideModelModal(); });
}

// ============================================================
// API 调用
// ============================================================
async function loadSessions() {
    try {
        const r = await fetch(`${API_BASE_URL}/api/sessions`);
        const d = await r.json();
        if (d.success) { sessions = d.data || []; renderSessionList(); }
    } catch (e) { console.error('loadSessions:', e); }
}

async function loadModels() {
    try {
        const r = await fetch(`${API_BASE_URL}/api/models`);
        const d = await r.json();
        if (d.success) { models = d.data || []; renderModelGrid(); }
    } catch (e) { console.error('loadModels:', e); }
}

async function createNewSession() {
    if (!selectedModel) { alert('请选择一个模型'); return; }
    showLoading(true);
    try {
        const r = await fetch(`${API_BASE_URL}/api/session`, {
            method: 'POST',
            headers: { 'Content-Type': 'application/json' },
            body: JSON.stringify({ model: selectedModel })
        });
        const d = await r.json();
        if (d.success) {
            currentSessionId = d.data.session_id;
            currentModel = d.data.model;
            await loadSessions();
            switchToChat();
            hideModelModal();
            el.messagesContainer.innerHTML = '';
        } else {
            alert('创建会话失败: ' + d.message);
        }
    } catch (e) {
        console.error('createSession:', e);
        alert('网络错误');
    } finally {
        showLoading(false);
    }
}

async function sendMessage() {
    const msg = el.messageInput.value.trim();
    if (!msg) { alert('请输入消息'); return; }
    if (!currentSessionId) { alert('请先选择或创建会话'); return; }

    el.sendBtn.disabled = true;
    try {
        // 添加用户消息
        addMessage('user', msg);
        el.messageInput.value = '';

        // 添加 AI 占位
        const aiMsgId = addMessage('assistant', '思考中...', true);

        const r = await fetch(`${API_BASE_URL}/api/message/async`, {
            method: 'POST',
            headers: { 'Content-Type': 'application/json' },
            body: JSON.stringify({ session_id: currentSessionId, message: msg })
        });
        if (!r.ok) throw new Error(`HTTP ${r.status}`);
        await processStream(r, aiMsgId);
    } catch (e) {
        console.error('sendMessage:', e);
        alert('消息发送失败');
    } finally {
        el.sendBtn.disabled = false;
    }
}

async function loadSessionHistory(sessionId) {
    try {
        const r = await fetch(`${API_BASE_URL}/api/session/${sessionId}/history`);
        const d = await r.json();
        return d.success ? (d.data || []) : [];
    } catch (e) {
        console.error('loadHistory:', e);
        return [];
    }
}

async function deleteSession(sessionId) {
    if (!confirm('确定删除该会话？不可撤销。')) return;
    try {
        await fetch(`${API_BASE_URL}/api/session/${sessionId}`, { method: 'DELETE' });
        await loadSessions();
        if (currentSessionId === sessionId) switchToWelcome();
    } catch (e) { console.error('deleteSession:', e); }
}

// ============================================================
// 流式处理
// ============================================================
async function processStream(response, msgId) {
    const reader = response.body.getReader();
    const decoder = new TextDecoder();
    let buffer = '';
    let acc = '';
    let lastUpdate = 0;

    while (true) {
        const { done, value } = await reader.read();
        if (done) break;

        buffer += decoder.decode(value, { stream: true });
        let idx;
        while ((idx = buffer.indexOf('\n')) !== -1) {
            const line = buffer.substring(0, idx).trim();
            buffer = buffer.substring(idx + 1);

            if (!line.startsWith('data: ')) continue;
            let payload = line.slice(6);

            if (payload === '[DONE]') {
                updateMessage(msgId, acc);
                return;
            }

            // 尝试解析 JSON 字符串
            if (payload.startsWith('"') && payload.endsWith('"')) {
                try {
                    payload = JSON.parse(payload);
                } catch (_) {
                    // 直接使用原始 payload
                }
            }

            if (payload) {
                acc += payload;
                const now = Date.now();
                if (now - lastUpdate > 300) {
                    updateMessage(msgId, acc);
                    lastUpdate = now;
                }
            }
        }
    }
    updateMessage(msgId, acc);
}

// ============================================================
// UI 渲染
// ============================================================
function renderSessionList() {
    el.sessionList.innerHTML = '';
    if (sessions.length === 0) {
        el.sessionList.innerHTML = '<div class="no-sessions">暂无会话记录</div>';
        return;
    }
    sessions.forEach(s => {
        const div = document.createElement('div');
        div.className = `session-item ${currentSessionId === s.id ? 'active' : ''}`;
        div.innerHTML = `
            <div class="session-header">
                <span class="session-time">${fmtTime(s.updated_at)}</span>
                <button class="session-delete" data-sid="${s.id}"><i class="fas fa-ellipsis-h"></i></button>
            </div>
            <div class="session-message">${escHtml(s.first_user_message || '新对话')}</div>
            <div class="session-model">${escHtml(s.model)}</div>
        `;
        div.addEventListener('click', e => {
            if (e.target.closest('.session-delete')) {
                deleteSession(s.id);
                return;
            }
            selectSession(s);
        });
        el.sessionList.appendChild(div);
    });
}

function renderModelGrid() {
    el.modelGrid.innerHTML = '';
    models.forEach(m => {
        const div = document.createElement('div');
        div.className = 'model-item';
        div.innerHTML = `<div class="model-name">${escHtml(m.name)}</div><div class="model-desc">${escHtml(m.desc)}</div>`;
        div.addEventListener('click', () => {
            document.querySelectorAll('.model-item').forEach(x => x.classList.remove('selected'));
            div.classList.add('selected');
            selectedModel = m.name;
            el.confirmBtn.disabled = false;
        });
        el.modelGrid.appendChild(div);
    });
}

async function selectSession(session) {
    currentSessionId = session.id;
    currentModel = session.model;
    renderSessionList();
    switchToChat();
    const history = await loadSessionHistory(session.id);
    renderHistory(history);
}

function renderHistory(history) {
    el.messagesContainer.innerHTML = '';
    history.forEach(msg => addMessage(msg.role, msg.content, false, msg.timestamp));
    scrollBottom();
}

function switchToChat() {
    el.welcomeScreen.style.display = 'none';
    el.chatInterface.style.display = 'flex';
    el.messagesContainer.innerHTML = '';
}

function switchToWelcome() {
    el.welcomeScreen.style.display = 'flex';
    el.chatInterface.style.display = 'none';
    currentSessionId = null;
    currentModel = null;
    renderSessionList();
}

// ============================================================
// 消息管理
// ============================================================
function addMessage(role, content, isStreaming = false, timestamp = null) {
    const id = 'msg-' + Date.now() + '-' + Math.random().toString(36).substr(2, 9);
    const div = document.createElement('div');
    div.className = `message ${role}`;
    div.id = id;

    const avatar = role === 'user' ? '<i class="fas fa-user"></i>' : '<i class="fas fa-robot"></i>';
    const time = timestamp ? fmtTime(timestamp) : '刚刚';

    div.innerHTML = `
        <div class="message-avatar">${avatar}</div>
        <div class="message-content">
            <div class="message-text">${isStreaming ? '<span class="streaming-indicator"><i class="fas fa-circle-notch fa-spin"></i> 思考中...</span>' : marked.parse(content)}</div>
            <div class="message-time">${time}</div>
        </div>
    `;

    if (role === 'assistant' && !isStreaming) {
        const copyBtn = document.createElement('button');
        copyBtn.className = 'copy-code-btn';
        copyBtn.innerHTML = '<i class="fas fa-copy"></i> 复制';
        copyBtn.style.position = 'absolute';
        copyBtn.style.top = '8px';
        copyBtn.style.right = '8px';
        copyBtn.style.opacity = '0.6';
        copyBtn.addEventListener('click', () => copyText(content));
        div.querySelector('.message-content').style.position = 'relative';
        div.querySelector('.message-content').appendChild(copyBtn);
    }

    el.messagesContainer.appendChild(div);
    if (!isStreaming) scrollBottom();
    return id;
}

function updateMessage(msgId, content) {
    const elMsg = document.getElementById(msgId);
    if (!elMsg) return;
    const textEl = elMsg.querySelector('.message-text');
    if (textEl) {
        textEl.innerHTML = marked.parse(content);
        // 为代码块添加复制按钮
        textEl.querySelectorAll('pre').forEach(pre => {
            if (pre.parentElement.classList.contains('code-block-wrapper')) return;
            const wrapper = document.createElement('div');
            wrapper.className = 'code-block-wrapper';
            pre.parentNode.insertBefore(wrapper, pre);
            wrapper.appendChild(pre);

            const btn = document.createElement('button');
            btn.className = 'copy-code-btn';
            btn.innerHTML = '<i class="fas fa-copy"></i> 复制';
            btn.addEventListener('click', () => copyText(pre.textContent));
            wrapper.appendChild(btn);
        });
    }
    scrollBottom();
}

// ============================================================
// 工具函数
// ============================================================
function scrollBottom() {
    requestAnimationFrame(() => { el.messagesContainer.scrollTop = el.messagesContainer.scrollHeight; });
}

function showModelModal() {
    selectedModel = null;
    el.confirmBtn.disabled = true;
    el.modelModal.style.display = 'flex';
    document.querySelectorAll('.model-item').forEach(x => x.classList.remove('selected'));
}

function hideModelModal() { el.modelModal.style.display = 'none'; }
function showLoading(v) { el.loadingOverlay.style.display = v ? 'flex' : 'none'; }

function updateCharCount() {
    const c = el.messageInput.value.length;
    el.charCount.textContent = `${c}/2000`;
    el.charCount.style.color = c > 1800 ? '#e53e3e' : c > 1500 ? '#dd6b20' : '#718096';
}

function fmtTime(ts) {
    if (!ts || ts <= 0) return '未知';
    const d = new Date(ts * 1000);
    if (isNaN(d.getTime())) return '未知';
    const diff = Date.now() - d;
    if (diff < 60000) return '刚刚';
    if (diff < 3600000) return Math.floor(diff / 60000) + '分钟前';
    if (diff < 86400000) return Math.floor(diff / 3600000) + '小时前';
    if (diff < 604800000) return Math.floor(diff / 86400000) + '天前';
    return d.toLocaleDateString('zh-CN');
}

function escHtml(s) {
    if (s == null) return '';
    return String(s).replace(/&/g, '&amp;').replace(/</g, '&lt;').replace(/>/g, '&gt;').replace(/"/g, '&quot;');
}

function copyText(text) {
    const ta = document.createElement('textarea');
    ta.value = text;
    ta.style.position = 'fixed';
    ta.style.left = '-9999px';
    document.body.appendChild(ta);
    ta.select();
    document.execCommand('copy');
    document.body.removeChild(ta);
}

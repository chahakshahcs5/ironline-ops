// Browser multiplayer transport bridge (WebTransport / WebRTC DataChannel / WebSocket fallback).
// Assign window.fpsCreateNetAdapter to override with a custom WebRTC DataChannel or WebTransport session.
(function (globalScope) {
  if (!globalScope || globalScope.fpsCreateNetAdapter) {
    return;
  }

  function resolveSocketUrl(rawUrl) {
    if (!rawUrl) return 'ws://127.0.0.1:3000/ws-relay?host=127.0.0.1&port=7777';
    if (rawUrl.startsWith('ws://') || rawUrl.startsWith('wss://') || rawUrl.startsWith('https://')) {
      return rawUrl;
    }
    const relayBase = (globalScope.FPS_WS_RELAY_BASE || 'ws://127.0.0.1:3000').replace(/\/+$/, '');
    const parts = rawUrl.split(':');
    const host = parts[0] || '127.0.0.1';
    const port = parts[1] || '7777';
    return `${relayBase}/ws-relay?host=${encodeURIComponent(host)}&port=${encodeURIComponent(port)}`;
  }

  globalScope.fpsCreateNetAdapter = function (url, onOpen, onMessage, onClose) {
    const resolvedUrl = resolveSocketUrl(url);
    const useWebTransport = typeof globalScope.WebTransport === 'function' && resolvedUrl.startsWith('https://');
    if (useWebTransport) {
      let wt = null;
      let closed = false;
      (async () => {
        try {
          wt = new globalScope.WebTransport(resolvedUrl);
          await wt.ready;
          if (!closed) onOpen();
          const reader = wt.datagrams.readable.getReader();
          while (!closed) {
            const { value, done } = await reader.read();
            if (done) break;
            if (value) onMessage(value.buffer);
          }
        } catch (_err) {
          // Fall through to close handler
        } finally {
          if (!closed) {
            closed = true;
            onClose();
          }
        }
      })();
      return {
        send(bytes) {
          if (wt && !closed) {
            const w = wt.datagrams.writable.getWriter();
            w.write(bytes).finally(() => w.releaseLock());
          }
        },
        close() {
          closed = true;
          if (wt) wt.close();
        }
      };
    }

    const ws = new WebSocket(resolvedUrl);
    ws.binaryType = 'arraybuffer';
    ws.onopen = () => onOpen();
    ws.onmessage = (ev) => {
      if (ev.data instanceof ArrayBuffer) {
        onMessage(ev.data);
      }
    };
    ws.onclose = () => onClose();
    ws.onerror = () => onClose();
    return {
      send(bytes) {
        if (ws.readyState === WebSocket.OPEN) ws.send(bytes);
      },
      close() {
        ws.close();
      }
    };
  };
})(typeof window !== 'undefined' ? window : globalThis);

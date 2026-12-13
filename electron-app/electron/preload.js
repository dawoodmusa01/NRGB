const { contextBridge, ipcRenderer } = require('electron');

// The renderer only ever sees these calls. No Node, no ipcRenderer,
// no filesystem — main.js validates every payload before it reaches the
// backend process or the settings file.
contextBridge.exposeInMainWorld('nrgb', {
  detect: () => ipcRenderer.invoke('nrgb:detect'),
  apply: (payload) => ipcRenderer.invoke('nrgb:apply', payload),
  restore: (payload) => ipcRenderer.invoke('nrgb:restore', payload),
  getSettings: () => ipcRenderer.invoke('nrgb:get-settings'),
  setSettings: (payload) => ipcRenderer.invoke('nrgb:set-settings', payload),
  profileSave: (payload) => ipcRenderer.invoke('nrgb:profile-save', payload),
  profileList: () => ipcRenderer.invoke('nrgb:profile-list'),
  profileLoad: (payload) => ipcRenderer.invoke('nrgb:profile-load', payload),
  profileApply: (payload) => ipcRenderer.invoke('nrgb:profile-apply', payload),
  profileDelete: (payload) => ipcRenderer.invoke('nrgb:profile-delete', payload),
  customApply: (payload) => ipcRenderer.invoke('nrgb:custom-apply', payload),
  peripheralApply: (payload) => ipcRenderer.invoke('nrgb:peripheral-apply', payload),
  getCapabilities: () => ipcRenderer.invoke('nrgb:get-capabilities'),
  getDevices: () => ipcRenderer.invoke('nrgb:get-devices'),
  getEffects: () => ipcRenderer.invoke('nrgb:get-effects'),
  getStatus: () => ipcRenderer.invoke('nrgb:get-status'),
  getConflicts: () => ipcRenderer.invoke('nrgb:get-conflicts'),
  releaseOwnership: () => ipcRenderer.invoke('nrgb:release-ownership'),
  windowControl: (action) => ipcRenderer.invoke('nrgb:window-control', action),
  onWindowState: (cb) => {
    const listener = (_e, state) => cb(state);
    ipcRenderer.on('nrgb:window-state', listener);
    return () => ipcRenderer.removeListener('nrgb:window-state', listener);
  },
});

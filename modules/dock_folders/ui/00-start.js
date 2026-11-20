/* FrameWork panel in Steam's main overlay. All nodes are owned by this module. */
(() => {
  'use strict';
  if (window.FrameWorkUI?.dispose) window.FrameWorkUI.dispose();
  // Where this script was loaded from: the PC's Bracer preview runs a second copy of it.
  const SELF_SRC = document.currentScript?.src || '';
  const PANEL = '@panel';

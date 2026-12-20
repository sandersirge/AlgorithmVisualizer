import { signal } from '@angular/core';
import { urlOptions } from './settings';

/**
 * Focus mode: the drawing, its caption and the playback bar fill the window; the header, the side
 * panels and the toolbar are gone (gui/panel_layout.hpp has the rules, App of the desktop app the same
 * behaviour). Not a setting: every visit starts without it, unless the address has ?focus=on. The
 * saved panel layout is never touched.
 */
const focus = signal(urlOptions().get('focus') === 'on');

export const focusMode = focus.asReadonly();

export function setFocusMode(on: boolean): void {
  focus.set(on);
}

/** Icons in the notation of the toolbar's tables (the desktop app's gui/bar_button.hpp) */
export const FOCUS_ICON = 'M-6 -2 L-6 -6 L-2 -6 M2 -6 L6 -6 L6 -2 M6 2 L6 6 L2 6 M-2 6 L-6 6 L-6 2';
export const LEAVE_FOCUS_ICON =
  'M-6 -2 L-2 -2 L-2 -6 M2 -6 L2 -2 L6 -2 M6 2 L2 2 L2 6 M-2 6 L-2 2 L-6 2';
export const SEARCH_ICON = 'O-1 -1 4.5 M2.3 2.3 L6 6';

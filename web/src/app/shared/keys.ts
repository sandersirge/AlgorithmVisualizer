/**
 * Space and Enter on a focused button, link or summary are that control's own action (a keyboard
 * user pressing the focused Pause button must not also toggle play through the page shortcut, or
 * the two cancel out). The shortcuts leave those keys alone there.
 */
export function controlKey(e: KeyboardEvent): boolean {
  if (e.key !== ' ' && e.key !== 'Enter') return false;
  const target = e.target;
  if (!(target instanceof Element)) return false;
  return (
    target.tagName === 'BUTTON' ||
    target.tagName === 'A' ||
    target.tagName === 'SUMMARY' ||
    target.getAttribute('role') === 'button'
  );
}

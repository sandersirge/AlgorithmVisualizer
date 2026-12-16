/**
 * Settings kept between visits (the last algorithm, sizes, speeds, ...), as the desktop app's
 * settings file (inc/core/settings.hpp) and with the same keys ("sort.algorithm", "race.speed", ...),
 * stored in localStorage. Values that do not parse fall back to the default.
 *
 * The page address can set options for one visit, like the desktop app's command line options:
 * #/sorting?algorithm=quick&view=race&size=40&seed=7&step=120. Any settings key works too
 * (?grid.columns=60). The page then saves what it shows, as after any change; with no-settings it
 * neither reads nor writes the saved settings (as --no-settings).
 */
export class Settings {
  static readonly STORAGE_KEY = 'algoviz.settings';
  private static instance: Settings | null = null;

  private values = new Map<string, string>();
  private saving = 0;
  /** False with ?no-settings: saved settings are neither read nor written */
  readonly persistent: boolean;

  private constructor(text: string | null, persistent: boolean) {
    this.persistent = persistent;
    if (!text) return;
    try {
      const parsed: unknown = JSON.parse(text);
      if (parsed && typeof parsed === 'object') {
        for (const [key, value] of Object.entries(parsed)) {
          if (typeof value === 'string') this.values.set(key, value);
        }
      }
    } catch {
      // A broken entry: start from the defaults
    }
  }

  /** The app's settings (loaded from localStorage on first use) */
  static get shared(): Settings {
    if (!Settings.instance) {
      const persistent = !urlOptions().has('no-settings');
      let text: string | null = null;
      try {
        text = persistent ? localStorage.getItem(Settings.STORAGE_KEY) : null;
      } catch {
        // Storage blocked (private mode, sandbox): settings last for this visit only
      }
      Settings.instance = new Settings(text, persistent);
    }
    return Settings.instance;
  }

  /** Settings from a stored text; not `persistent`: changes are never saved */
  static parse(text: string | null, persistent = true): Settings {
    return new Settings(text, persistent);
  }

  serialize(): string {
    return JSON.stringify(Object.fromEntries([...this.values].sort()));
  }

  get(key: string): string | undefined {
    return this.values.get(key);
  }
  getString(key: string, fallback: string): string {
    return this.values.get(key) ?? fallback;
  }
  /** The value clamped to [lo, hi], or the fallback when it is missing or not a number */
  getInt(key: string, fallback: number, lo: number, hi: number): number {
    const v = Number(this.values.get(key));
    if (this.values.get(key) === undefined || !Number.isFinite(v)) return fallback;
    return Math.min(Math.max(Math.trunc(v), lo), hi);
  }
  getDouble(key: string, fallback: number, lo: number, hi: number): number {
    const v = Number(this.values.get(key));
    if (this.values.get(key) === undefined || !Number.isFinite(v)) return fallback;
    return Math.min(Math.max(v, lo), hi);
  }
  getBool(key: string, fallback: boolean): boolean {
    const v = this.values.get(key);
    return v === 'true' ? true : v === 'false' ? false : fallback;
  }

  set(key: string, value: string | number | boolean): void {
    const text = String(value);
    if (this.values.get(key) === text) return;
    this.values.set(key, text);
    this.scheduleSave();
  }

  private scheduleSave(): void {
    if (!this.persistent || this.saving) return;
    // Many settings change together (a slider drag): write once a little later
    this.saving = window.setTimeout(() => {
      this.saving = 0;
      try {
        localStorage.setItem(Settings.STORAGE_KEY, this.serialize());
      } catch {
        // Storage full or blocked: keep the settings for this visit
      }
    }, 300);
  }
}

/** The options in the page address after the route: #/grid?algorithm=astar&preset=2 */
export function urlOptions(
  hash = typeof location === 'undefined' ? '' : location.hash,
): URLSearchParams {
  const question = hash.indexOf('?');
  return new URLSearchParams(question < 0 ? '' : hash.slice(question + 1));
}

/**
 * Settings for a page's first view: the saved ones, overridden by the address. `aliases` map the
 * short address names to settings keys ({ algorithm: 'sort.algorithm', size: 'sort.size' }).
 */
export function startSettings(aliases: Record<string, string>): Settings {
  const settings = Settings.shared;
  const options = urlOptions();
  // A copy that is never saved: the address sets options for this visit only
  const merged = Settings.parse(settings.serialize(), false);
  for (const [name, value] of options) {
    const key = aliases[name] ?? (name.includes('.') ? name : null);
    if (key) merged.set(key, value);
  }
  return merged;
}

/** An address that opens the page with these options (the "Copy link" button) */
export function shareLink(
  route: string,
  options: Record<string, string | number | boolean>,
): string {
  const params = new URLSearchParams();
  for (const [key, value] of Object.entries(options)) params.set(key, String(value));
  const base = location.href.split('#')[0];
  return `${base}#/${route}?${params.toString()}`;
}

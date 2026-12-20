import { ChangeDetectionStrategy, Component, effect, input, signal } from '@angular/core';
import {
  Scenario,
  ScenarioTab,
  readScenario,
  scenarioCode,
  scenarioJson,
  scenarioTabName,
} from '../core/scenario';
import { download, exportStamp } from './export-panel';
import { urlOptions } from './settings';
import { notify } from './status-bar';

/** Loads a scenario into a tab; returns an error ('' when loaded) and adds notes */
export type ScenarioLoader = (scenario: Scenario, notes: string[]) => string;

/**
 * Reads a scenario (JSON, a code or a link) and loads it into the tab, as the desktop app's Load
 * does: the same messages. ok is false when nothing changed.
 */
export function openScenario(
  text: string,
  tab: ScenarioTab,
  load: ScenarioLoader,
): { ok: boolean; message: string } {
  const read = readScenario(text);
  if (!read.scenario) return { ok: false, message: read.error };
  const name = scenarioTabName(read.scenario.input.tab);
  if (read.scenario.input.tab !== tab)
    return { ok: false, message: `This is a ${name} scenario: open the ${name} tab to load it.` };
  const error = load(read.scenario, read.notes);
  if (error) return { ok: false, message: error };
  return { ok: true, message: [`Loaded the ${name} scenario.`, ...read.notes].join(' ') };
}

/** ?scenario=CODE in the address: loads it (after the settings); '' when there is none */
export function scenarioFromAddress(tab: ScenarioTab, load: ScenarioLoader): string {
  const code = urlOptions().get('scenario');
  return code ? openScenario(code, tab, load).message : '';
}

/**
 * Scenario: the tab's input, algorithm and step as a JSON file or a short code (the desktop app
 * reads both), and loading a file, a code, a link or pasted JSON.
 */
@Component({
  selector: 'app-scenario-panel',
  changeDetection: ChangeDetectionStrategy.OnPush,
  template: `
    <div class="buttons">
      <button (click)="save()" title="The tab's input, algorithm and step as a JSON file">
        Save scenario
      </button>
      <button (click)="copyCode()" title="The same as a short code (the desktop app loads it too)">
        Copy code
      </button>
      <button (click)="file.click()" title="Loads a scenario file saved by either app">
        Open file…
      </button>
      <input #file type="file" hidden accept=".json,application/json" (change)="openFile($event)" />
    </div>
    <form class="row" (submit)="$event.preventDefault(); open(source.value)">
      <input #source placeholder="code or link" aria-label="Scenario code or link" />
      <button type="submit">Load</button>
    </form>
    <details>
      <summary>Paste JSON</summary>
      <textarea #json rows="6" aria-label="Scenario JSON" spellcheck="false"></textarea>
      <button (click)="open(json.value)">Load JSON</button>
    </details>
    @if (message() || notice()) {
      <p class="message">{{ message() || notice() }}</p>
    }
  `,
  styles: `
    .buttons,
    .row {
      display: flex;
      flex-wrap: wrap;
      gap: var(--space-2);
    }
    .row {
      margin-top: var(--space-2);
      flex-wrap: nowrap;
    }
    .row input {
      flex: 1;
      min-width: 0;
    }
    details {
      margin-top: var(--space-2);
    }
    summary {
      color: var(--muted);
    }
    textarea {
      box-sizing: border-box;
      width: 100%;
      margin: var(--space-1) 0;
      font-family: var(--mono, monospace);
      font-size: var(--font-caption);
      background: var(--panel-2);
      color: var(--text);
      border: var(--border-width) solid var(--border);
      border-radius: var(--radius-control);
      padding: var(--space-1) var(--space-2);
    }
    .message {
      color: var(--muted);
      font-size: var(--font-caption);
      margin: var(--space-2) 0 0;
    }
  `,
})
export class ScenarioPanel {
  readonly tab = input.required<ScenarioTab>();
  /** The tab's input now (null: nothing to save) */
  readonly scenario = input.required<() => Scenario | null>();
  readonly load = input.required<ScenarioLoader>();
  /** Shown until the first action here (e.g. what loading ?scenario= said) */
  readonly notice = input('');

  protected readonly message = signal('');
  // The status bar shows what saving, copying and loading said (and the address's scenario notes)
  private readonly toStatusBar = [
    effect(() => notify(this.message())),
    effect(() => notify(this.notice())),
  ];

  protected save(): void {
    const scenario = this.scenario()();
    if (!scenario) {
      this.message.set('This tab has no scenario to save.');
      return;
    }
    const name = `algoviz-${scenario.input.tab}-${exportStamp()}.json`;
    download(new Blob([scenarioJson(scenario)], { type: 'application/json' }), name);
    this.message.set(`Saved the scenario as ${name}`);
  }

  protected copyCode(): void {
    const scenario = this.scenario()();
    if (!scenario) {
      this.message.set('This tab has no scenario to copy.');
      return;
    }
    const code = scenarioCode(scenario);
    const copied = `Copied the code (${code.length} characters): paste it in Load here or in the desktop app.`;
    navigator.clipboard?.writeText(code).then(
      () => this.message.set(copied),
      () => this.message.set(code),
    );
  }

  protected openFile(event: globalThis.Event): void {
    const element = event.target as HTMLInputElement;
    const file = element.files?.[0];
    element.value = ''; // the same file again is a new choice
    if (!file) return;
    file.text().then(
      (text) => this.open(text),
      () => this.message.set(`Could not read ${file.name}`),
    );
  }

  protected open(text: string): void {
    if (!text.trim()) return;
    this.message.set(openScenario(text, this.tab(), this.load()).message);
  }
}

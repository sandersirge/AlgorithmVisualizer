import {
  ChangeDetectionStrategy,
  Component,
  DestroyRef,
  ElementRef,
  computed,
  effect,
  inject,
  output,
  signal,
  untracked,
  viewChild,
} from '@angular/core';
import { NavigationEnd, Router } from '@angular/router';
import { onPage, pageCommands, pressKey, searchOpen, takeTypedAhead } from './commands';
import { SEARCH_ICON, focusMode, setFocusMode } from './focus';
import { changePanels, panelState } from './panels';
import {
  Mark,
  SearchEntry,
  SearchResult,
  loadRecent,
  moveSelection,
  remember,
  saveRecent,
  search,
  searchEntries,
} from './search';
import { setAllSections } from './sections';
import { Settings } from './settings';
import { notify } from './status-bar';
import { changeView, currentView } from './theme';
import { ToolIcon } from './tool-bar';
import { ShortcutTab, shortcutsOpen } from './toolbar';
import { showTour } from './tour';

const ROUTES: Record<ShortcutTab, string> = {
  sort: '/sorting',
  grid: '/grid',
  graph: '/graph',
  structures: '/structures',
};
/** PageUp and PageDown move this far */
const PAGE = 8;
const RESULT_ID = 'search-result-';

/** A text in pieces, the matched letters marked */
function pieces(text: string, marks: readonly Mark[]): { text: string; mark: boolean }[] {
  const out: { text: string; mark: boolean }[] = [];
  let at = 0;
  for (const m of marks) {
    out.push({ text: text.slice(at, m.at), mark: false });
    out.push({ text: text.slice(m.at, m.at + m.length), mark: true });
    at = m.at + m.length;
  }
  out.push({ text: text.slice(at), mark: false });
  return out.filter((p) => p.text !== '');
}

/**
 * The search palette (Ctrl+K, or the button in the header), as the desktop app's App::searchPalette: a
 * text field and the list of what it finds (search.ts). A modal dialog with a combobox and its listbox:
 * the focus stays in the field, the arrows move the active option, and the browser gives the focus back
 * afterwards. What is chosen runs through the same code as the lists, buttons and keys.
 */
@Component({
  selector: 'app-search-palette',
  changeDetection: ChangeDetectionStrategy.OnPush,
  imports: [ToolIcon],
  template: `
    <dialog
      #dialog
      aria-modal="true"
      aria-label="Search"
      (close)="closed()"
      (click)="beside($event)"
    >
      <div class="body">
        <div class="field">
          <app-tool-icon [icon]="icon" />
          <input
            #field
            type="text"
            role="combobox"
            aria-label="Search algorithms and actions"
            aria-autocomplete="list"
            aria-expanded="true"
            aria-controls="search-results"
            [attr.aria-activedescendant]="results().length ? activeId() : null"
            placeholder="Search algorithms, mazes, graphs and actions"
            autocomplete="off"
            autocapitalize="off"
            spellcheck="false"
            maxlength="120"
            [value]="query()"
            (input)="type(field.value)"
          />
        </div>
        <ul id="search-results" role="listbox" aria-label="Results">
          @for (row of rows(); track row.result.entry.id; let i = $index) {
            @if (row.result.heading) {
              <li class="heading" role="presentation">{{ row.result.heading }}</li>
            }
            <li
              class="result"
              role="option"
              [id]="resultId + i"
              [class.selected]="i === selected()"
              [attr.aria-selected]="i === selected()"
              (pointermove)="point($event, i)"
              (click)="choose(row.result)"
            >
              <span class="name">
                @for (p of row.name; track $index) {
                  @if (p.mark) {
                    <mark [textContent]="p.text"></mark>
                  } @else {
                    <span [textContent]="p.text"></span>
                  }
                }
              </span>
              <span class="detail">
                @for (p of row.detail; track $index) {
                  @if (p.mark) {
                    <mark [textContent]="p.text"></mark>
                  } @else {
                    <span [textContent]="p.text"></span>
                  }
                }
              </span>
              @if (row.result.entry.key) {
                <kbd>{{ row.result.entry.key }}</kbd>
              }
            </li>
          } @empty {
            <li class="nothing" role="presentation">Nothing found</li>
          }
        </ul>
        <footer>
          <span class="keys" aria-hidden="true"
            ><kbd>↑</kbd> <kbd>↓</kbd> choose <kbd>Enter</kbd> open <kbd>Esc</kbd> close</span
          >
          <span role="status">{{ count() }}</span>
        </footer>
      </div>
    </dialog>
  `,
  styles: `
    dialog {
      width: min(600px * max(1, 0.85 * var(--text-scale, 1)), 100vw - 2 * var(--space-3));
      /* The top stays where it is while the list grows and shrinks */
      margin-top: 14dvh;
      max-height: calc(82dvh);
      padding: 0;
      overflow: hidden;
      color: var(--text);
      background: var(--popup);
      border: var(--border-width) solid var(--border-strong);
      border-radius: var(--radius-card);
      box-shadow: 0 6px 24px rgb(0 0 0 / 0.3);
    }
    dialog[open] {
      display: flex;
      animation: search-in var(--motion-base) var(--ease-out);
    }
    dialog::backdrop {
      background: rgb(0 0 0 / 0.35);
    }
    @keyframes search-in {
      from {
        opacity: 0;
      }
    }
    .body {
      flex: 1;
      min-width: 0;
      display: flex;
      flex-direction: column;
      gap: var(--space-3);
      padding: var(--space-4);
    }
    .field {
      flex: none;
      display: flex;
      align-items: center;
      gap: var(--space-3);
      margin: 0;
      color: var(--muted);
    }
    /* 16 px at least: iOS zooms into smaller fields */
    @media (pointer: coarse) {
      .field input {
        font-size: max(16px, var(--font-body));
        min-height: 40px;
      }
    }
    ul {
      min-height: 0;
      max-height: 420px;
      overflow-y: auto;
      overscroll-behavior: contain;
      margin: 0;
      padding: 0;
      list-style: none;
    }
    .heading {
      padding: var(--space-1) var(--space-2);
      color: var(--accent-2);
      font-size: var(--font-caption);
    }
    .result {
      display: flex;
      align-items: center;
      gap: var(--space-1) var(--space-4);
      min-height: 32px;
      padding: var(--space-1) var(--space-2);
      border-radius: var(--radius-control);
      cursor: pointer;
      scroll-margin: var(--space-1);
    }
    .result.selected {
      background: var(--tab-selected);
    }
    .name {
      flex: 1 0 auto;
      max-width: 100%;
      white-space: pre-wrap;
    }
    .detail {
      flex: 0 1 auto;
      min-width: 0;
      overflow: hidden;
      color: var(--muted);
      font-size: var(--font-caption);
      text-overflow: ellipsis;
      white-space: pre;
    }
    .selected .detail {
      color: var(--text);
    }
    mark {
      color: var(--accent);
      background: none;
      text-decoration: underline;
      text-underline-offset: 2px;
    }
    .selected mark {
      color: inherit;
    }
    kbd {
      flex: none;
      min-width: 1.8em;
      padding: 1px 5px;
      text-align: center;
      font: inherit;
      font-size: var(--font-caption);
      color: var(--text);
      background: var(--panel-2);
      border: var(--border-width) solid var(--border-strong);
      border-radius: var(--radius-chip);
    }
    .nothing {
      padding: var(--space-2);
      color: var(--muted);
    }
    footer {
      flex: none;
      display: flex;
      justify-content: space-between;
      gap: var(--space-3);
      padding-top: var(--space-2);
      color: var(--muted);
      font-size: var(--font-caption);
      border-top: var(--border-width) solid var(--border);
    }
    .keys kbd:not(:first-child) {
      margin-left: var(--space-1);
    }
    /* Phones: where it is from below the name; no key hints */
    @media (max-width: 480px) {
      dialog {
        margin-top: var(--space-4);
        max-height: calc(100dvh - 2 * var(--space-4));
      }
      .body {
        padding: var(--space-3);
      }
      ul {
        max-height: none;
      }
      .result {
        flex-wrap: wrap;
        padding-block: var(--space-2);
      }
      .name {
        flex-basis: calc(100% - 90px);
        flex-shrink: 1;
      }
      .detail {
        order: 1;
        flex-basis: 100%;
      }
      .keys {
        display: none;
      }
    }
  `,
})
export class SearchPalette {
  /** The View menu was asked for (it is the app's) */
  readonly viewSettings = output<void>();

  protected readonly open = searchOpen;
  protected readonly icon = SEARCH_ICON;
  protected readonly resultId = RESULT_ID;
  protected readonly query = signal('');
  protected readonly selected = signal(0);
  private readonly entries = signal<SearchEntry[]>([]);
  private readonly recent = signal<string[]>([]);
  private tab: ShortcutTab = 'sort';
  private closing = false;
  private readonly dialog = viewChild.required<ElementRef<HTMLDialogElement>>('dialog');
  private readonly router = inject(Router);

  protected readonly results = computed(() =>
    search(this.entries(), this.query(), this.recent(), this.tab),
  );
  protected readonly rows = computed(() =>
    this.results().map((result) => ({
      result,
      name: pieces(result.entry.name, result.name),
      detail: pieces(result.entry.detail, result.detail),
    })),
  );
  protected readonly activeId = computed(() => `${RESULT_ID}${this.selected()}`);
  protected readonly count = computed(() => {
    const n = this.results().length;
    return this.query().trim() ? `${n} result${n === 1 ? '' : 's'}` : '';
  });

  constructor() {
    const destroy = inject(DestroyRef);
    effect(() => {
      const open = this.open();
      const dialog = this.dialog().nativeElement;
      if (open && !dialog.open) {
        untracked(() => this.begin());
        dialog.showModal(); // the field is its first stop and gets the focus
      } else if (!open && dialog.open) {
        this.hide();
      }
    });

    let first = !this.router.navigated;
    const navigation = this.router.events.subscribe((e) => {
      if (!(e instanceof NavigationEnd)) return;
      if (!first) this.open.set(false); // Back or Forward while it is open
      first = false;
    });
    destroy.onDestroy(() => navigation.unsubscribe());

    // Before every other key handler: while the palette is open only it gets keys (text goes to the
    // field by itself)
    const key = (e: KeyboardEvent): void => {
      if (!this.open()) return;
      e.stopPropagation();
      if (!e.isComposing && this.key(e)) e.preventDefault();
    };
    window.addEventListener('keydown', key, { capture: true });
    destroy.onDestroy(() => window.removeEventListener('keydown', key, { capture: true }));
  }

  /** At once, so that the next key is the page's again (or opens the palette anew) */
  private hide(): void {
    this.open.set(false);
    const dialog = this.dialog().nativeElement;
    if (!dialog.open) return;
    this.closing = true;
    dialog.close();
    // The hidden field would keep the focus until the next frame, and a quick key would go to it
    const field = document.activeElement;
    if (field instanceof HTMLElement && dialog.contains(field)) field.blur();
  }

  /** The close event comes later, when the palette may be open again: only the browser's own counts */
  protected closed(): void {
    if (!this.closing) this.open.set(false);
    this.closing = false;
  }

  private begin(): void {
    const page = pageCommands();
    const look = currentView();
    this.tab = page?.tab ?? this.routeTab();
    this.entries.set(
      searchEntries({
        tab: this.tab,
        view: page?.view() ?? 'animation',
        dark: look.look === 'dark',
        standardPalette: look.palette === 'standard',
        reducedMotion: panelState().reducedMotion,
        focus: focusMode(),
        canUndo: page?.canUndo?.() ?? false,
        canRedo: page?.canRedo?.() ?? false,
        app: 'web',
      }),
    );
    this.recent.set(loadRecent(Settings.shared));
    this.query.set(takeTypedAhead());
    this.selected.set(0);
  }

  private routeTab(): ShortcutTab {
    const tabs = Object.keys(ROUTES) as ShortcutTab[];
    return tabs.find((t) => this.router.url.startsWith(ROUTES[t])) ?? 'sort';
  }

  protected type(text: string): void {
    this.query.set(text);
    this.selected.set(0);
    this.dialog().nativeElement.querySelector('ul')?.scrollTo(0, 0);
  }

  private key(e: KeyboardEvent): boolean {
    const step = { ArrowDown: 1, ArrowUp: -1, PageDown: PAGE, PageUp: -PAGE }[e.key];
    if (step !== undefined) {
      this.selected.set(moveSelection(this.selected(), step, this.results().length));
      const list = this.dialog().nativeElement.querySelector('ul');
      // The first result with its heading
      if (this.selected() === 0) list?.scrollTo(0, 0);
      else list?.querySelector(`#${this.activeId()}`)?.scrollIntoView({ block: 'nearest' });
      return true;
    }
    if (e.key === 'Enter') {
      const result = this.results()[this.selected()];
      if (result) this.choose(result);
      return true;
    }
    if (e.key === 'Escape') {
      this.hide();
      return true;
    }
    return e.key === 'Tab'; // the field is the only stop
  }

  /** The mouse selects when it moves, so the keys are not overruled by where it rests */
  protected point(e: PointerEvent, i: number): void {
    if (e.movementX !== 0 || e.movementY !== 0) this.selected.set(i);
  }

  /** A click on the dialog itself is one on its backdrop: the body fills the rest */
  protected beside(e: MouseEvent): void {
    if (e.target === this.dialog().nativeElement) this.hide();
  }

  protected choose(result: SearchResult): void {
    this.hide();
    const entry = result.entry;
    const id = entry.id.slice(entry.id.indexOf('/') + 1);
    if (entry.tab === '') {
      this.act(id);
      return;
    }
    if (entry.kind === 'algorithm') {
      saveRecent(remember(this.recent(), entry.id), Settings.shared);
      onPage(entry.tab, (page) => {
        // A race does not show the selected algorithm; the benchmark highlights it
        if (page.view() === 'race') page.setView?.('animation');
        page.select(id);
      });
    } else {
      onPage(entry.tab, (page) => page.preset?.(Number(id)));
    }
    this.show(entry.tab);
  }

  private show(tab: ShortcutTab): void {
    if (pageCommands()?.tab !== tab) void this.router.navigateByUrl(ROUTES[tab]);
  }

  private act(id: string): void {
    const page = pageCommands();
    if (id.startsWith('tab_')) return this.show(id.slice(4) as ShortcutTab);
    if (id.startsWith('view_'))
      return page?.setView?.(id.slice(5) as 'animation' | 'race' | 'benchmark');
    switch (id) {
      case 'play':
        return pressKey(' ');
      case 'restart':
        return pressKey('Home');
      case 'end':
        return pressKey('End');
      case 'random':
        return pressKey('r');
      case 'undo':
      case 'redo':
        return page?.undo?.(id === 'redo');
      case 'theme_dark':
      case 'theme_light':
        return changeView({ look: id === 'theme_dark' ? 'dark' : 'light' });
      case 'palette_safe':
      case 'palette_standard':
        return changeView({ palette: id === 'palette_safe' ? 'colour-blind' : 'standard' });
      case 'motion_off':
      case 'motion_on':
        return changePanels({ reducedMotion: id === 'motion_off' });
      case 'focus_on':
      case 'focus_off':
        return setFocusMode(id === 'focus_on');
      case 'fold':
      case 'unfold':
        setAllSections('left', id === 'unfold');
        return setAllSections('right', id === 'unfold');
      case 'help':
        return shortcutsOpen.set(true);
      case 'tour':
        return showTour();
      case 'about':
        return this.viewSettings.emit();
      case 'link':
        return this.copy(page?.link() ?? location.href);
    }
  }

  private copy(url: string): void {
    const copied = navigator.clipboard?.writeText(url) ?? Promise.reject();
    copied.then(
      () => notify('Copied a link to this view.'),
      () => notify(url),
    );
  }
}

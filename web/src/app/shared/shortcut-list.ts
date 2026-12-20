import {
  ChangeDetectionStrategy,
  Component,
  DestroyRef,
  ElementRef,
  computed,
  effect,
  inject,
  signal,
  viewChild,
} from '@angular/core';
import { NavigationEnd, Router } from '@angular/router';
import { urlOptions } from './settings';
import { ToolIcon } from './tool-bar';
import { Shortcut, ShortcutTab, shortcuts, shortcutsOpen } from './toolbar';

const TABS: { route: string; tab: ShortcutTab; name: string }[] = [
  { route: '/sorting', tab: 'sort', name: 'Sorting' },
  { route: '/grid', tab: 'grid', name: 'Grid' },
  { route: '/graph', tab: 'graph', name: 'Graph' },
  { route: '/structures', tab: 'structures', name: 'Data structures' },
];

/**
 * The list of the current tab's shortcuts ("?", or the button at the end of the toolbar), as the
 * desktop app's App::shortcutList. A modal dialog: the browser keeps the focus inside and gives it
 * back afterwards. Closes with Escape, "?", the button or a click beside it.
 */
@Component({
  selector: 'app-shortcut-list',
  changeDetection: ChangeDetectionStrategy.OnPush,
  imports: [ToolIcon],
  template: `
    <dialog
      #dialog
      role="dialog"
      aria-modal="true"
      aria-labelledby="shortcuts-title"
      (close)="open.set(false)"
      (click)="beside($event)"
    >
      @if (open()) {
        <div class="body">
          <header>
            <h2 id="shortcuts-title">Keyboard shortcuts</h2>
            <span>{{ tab().name }}</span>
            <button (click)="open.set(false)" title="Close  (Esc)" aria-label="Close">
              <app-tool-icon icon="M-4 -4 L4 4 M4 -4 L-4 4" />
            </button>
          </header>
          <div class="columns">
            @for (group of groups(); track group.name) {
              <section>
                <h3>{{ group.name }}</h3>
                <dl>
                  @for (row of group.rows; track row.keys) {
                    <dt>
                      @for (key of row.keys.split(' '); track key) {
                        <kbd>{{ key }}</kbd>
                      }
                    </dt>
                    <dd>{{ row.what }}</dd>
                  }
                </dl>
              </section>
            }
          </div>
        </div>
      }
    </dialog>
  `,
  styles: `
    dialog {
      width: min(820px, 100vw - 2 * var(--space-4));
      max-height: calc(100dvh - 2 * var(--space-5));
      padding: 0;
      overflow: auto;
      color: var(--text);
      background: var(--popup);
      border: var(--border-width) solid var(--border-strong);
      border-radius: var(--radius-card);
      box-shadow: 0 6px 24px rgb(0 0 0 / 0.3);
    }
    dialog[open] {
      animation: shortcuts-in var(--motion-base) var(--ease-out);
    }
    /* The dialog itself has the focus when it opens, so the keys scroll it */
    dialog:focus-visible {
      outline: none;
    }
    dialog::backdrop {
      background: rgb(0 0 0 / 0.35);
    }
    @keyframes shortcuts-in {
      from {
        opacity: 0;
      }
    }
    .body {
      padding: var(--space-4) var(--space-5) var(--space-5);
    }
    header {
      display: flex;
      align-items: baseline;
      gap: var(--space-3);
    }
    h2 {
      margin: 0;
      color: var(--accent);
    }
    header span {
      color: var(--muted);
      font-size: var(--font-caption);
    }
    header button {
      margin-left: auto;
      align-self: center;
      display: inline-flex;
      align-items: center;
      justify-content: center;
      min-width: 32px;
      min-height: 32px;
      padding: 0;
    }
    .columns {
      columns: 2;
      column-gap: var(--space-5);
    }
    section {
      break-inside: avoid;
    }
    h3 {
      margin: 0;
      padding: var(--space-3) 0 var(--space-1);
      color: var(--accent-2);
      font-size: var(--font-caption);
      font-weight: 600;
      letter-spacing: 0.08em;
      text-transform: uppercase;
      border-bottom: var(--border-width) solid var(--border);
    }
    dl {
      display: grid;
      grid-template-columns: calc(116px * var(--text-scale, 1)) 1fr;
      gap: var(--space-1) var(--space-3);
      margin: var(--space-2) 0 0;
      font-size: var(--font-caption);
    }
    dt {
      display: flex;
      flex-wrap: wrap;
      align-content: start;
      gap: var(--space-1);
    }
    dd {
      margin: 0;
      padding-top: 2px;
      color: var(--paragraph);
    }
    kbd {
      min-width: 1.8em;
      padding: 1px 5px;
      text-align: center;
      font: inherit;
      background: var(--panel-2);
      border: var(--border-width) solid var(--border-strong);
      border-radius: var(--radius-chip);
    }
    @media (max-width: 720px) {
      .columns {
        columns: 1;
      }
      .body {
        padding: var(--space-3) var(--space-4) var(--space-4);
      }
    }
  `,
})
export class ShortcutList {
  protected readonly open = shortcutsOpen;
  private readonly dialog = viewChild.required<ElementRef<HTMLDialogElement>>('dialog');
  private readonly url = signal('');
  protected readonly tab = computed(
    () => TABS.find((t) => this.url().startsWith(t.route)) ?? TABS[0],
  );
  protected readonly groups = computed(() => {
    const groups: { name: string; rows: Shortcut[] }[] = [];
    for (const row of shortcuts(this.tab().tab)) {
      if (groups.at(-1)?.name !== row.group) groups.push({ name: row.group, rows: [] });
      groups.at(-1)!.rows.push(row);
    }
    return groups;
  });

  constructor() {
    const router = inject(Router);
    const destroy = inject(DestroyRef);
    let first = true;
    const navigation = router.events.subscribe((e) => {
      if (!(e instanceof NavigationEnd)) return;
      this.url.set(e.urlAfterRedirects);
      // ?help=on: open at the start (as the desktop --option help=on); else a new page closes it
      this.open.set(first && urlOptions().get('help') === 'on');
      first = false;
    });
    destroy.onDestroy(() => navigation.unsubscribe());

    effect(() => {
      const dialog = this.dialog().nativeElement;
      if (this.open() && !dialog.open) dialog.showModal();
      else if (!this.open() && dialog.open) dialog.close();
    });

    // Before the pages' own key handlers: while the list is open they get no keys
    const key = (e: KeyboardEvent): void => {
      const typing = (e.target as Element | null)?.closest?.(
        'input:not([type=range], [type=checkbox], [type=radio]), textarea, select',
      );
      const ask = e.key === '?' && !e.ctrlKey && !e.metaKey && !typing;
      if (ask) {
        this.open.set(!this.open());
        e.preventDefault();
      }
      if (ask || this.open()) e.stopPropagation();
    };
    window.addEventListener('keydown', key, { capture: true });
    destroy.onDestroy(() => window.removeEventListener('keydown', key, { capture: true }));
  }

  /** A click on the dialog itself is one on its backdrop: the body fills the rest */
  protected beside(e: MouseEvent): void {
    if (e.target === this.dialog().nativeElement) this.open.set(false);
  }
}

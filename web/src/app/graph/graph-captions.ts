import { Caption } from '../shared/run-controller';

/** A caption around a coloured node or edge: before + it + after */
export interface Wording {
  before: string;
  after: string;
}

/**
 * What the generic events mean in an algorithm (key = its id) or a family (key = the family), where
 * the default wording does not fit. Unset = the default. In the group wordings {} is the group + 1.
 * The desktop app has the same table (src/gui/graph_mode_panels.cpp).
 */
export interface CaptionWords {
  key: string;
  /** NodeGroup (with groupOther set: group 0 only) */
  group?: Wording;
  /** NodeGroup, groups 1 and up, when they mean something else (two sides) */
  groupOther?: Wording;
  /** EdgeMark Candidate */
  candidate?: Wording;
  /** EdgeMark Tree */
  tree?: Wording;
  /** EdgeMark Rejected */
  rejected?: Wording;
  /** EdgeMark None */
  released?: Wording;
  /** EdgeMark None, from Tree */
  releasedTree?: Wording;
  /** Mark Path */
  path?: Wording;
  /** Mark Path on a directed graph */
  pathDirected?: Wording;
}

const COMPONENT_NUMBER: Wording = { before: '', after: ' belongs to component {}' };
const COLOUR_NUMBER: Wording = { before: '', after: ' gets colour {}' };
const ON_TOUR: Wording = { before: 'Edge ', after: ' is on the tour' };
const LEAVES_TOUR: Wording = { before: 'Edge ', after: ' leaves the tour' };

export const CAPTION_WORDS: readonly CaptionWords[] = [
  { key: 'topological', tree: { before: 'Remove edge ', after: '' } },
  { key: 'tarjan', group: COMPONENT_NUMBER },
  {
    key: 'kosaraju',
    group: COMPONENT_NUMBER,
    tree: { before: 'Follow ', after: ' backwards' },
  },
  {
    key: 'articulation',
    candidate: { before: 'Go down edge ', after: '' },
    tree: { before: 'Edge ', after: ' is a bridge' },
    released: { before: 'Edge ', after: ' is not a bridge' },
    path: { before: '', after: ' is a cut vertex' },
  },
  {
    key: 'hierholzer',
    candidate: { before: 'Walk along edge ', after: '' },
    tree: { before: 'Edge ', after: ' goes into the tour' },
    path: { before: '', after: ' has an odd degree' },
    pathDirected: { before: '', after: ' has out-degree != in-degree' },
  },
  {
    key: 'greedy_colouring',
    group: COLOUR_NUMBER,
    candidate: { before: 'Edge ', after: ' leads to a coloured neighbour' },
    released: { before: 'Done with edge ', after: '' },
  },
  { key: 'dsatur', group: COLOUR_NUMBER },
  {
    key: 'bipartite',
    group: { before: '', after: ' goes on side {}' },
    rejected: { before: 'Edge ', after: ' is on the odd cycle' },
    path: { before: '', after: ' is on the odd cycle' },
  },
  { key: 'tsp_nearest', tree: ON_TOUR, releasedTree: LEAVES_TOUR },
  { key: 'tsp_2opt', tree: ON_TOUR, releasedTree: LEAVES_TOUR },
  {
    key: 'hopcroft_karp',
    group: { before: '', after: ' is on the left side' },
    groupOther: { before: '', after: ' is on the right side' },
    tree: { before: 'Edge ', after: ' joins the matching' },
    rejected: { before: 'Edge ', after: ' joins two nodes of the same side' },
    releasedTree: { before: 'Edge ', after: ' leaves the matching' },
  },
  {
    key: 'Flow and matching',
    group: { before: '', after: ' is on the source side' },
    groupOther: { before: '', after: ' is on the sink side' },
  },
  // D* Lite: group 1 is the agent, 0 the nodes it walked
  {
    key: 'dstar_lite',
    group: { before: '', after: ' has been walked' },
    groupOther: { before: 'The agent is at ', after: '' },
  },
];

/** The row of the algorithm, else of its family, else an empty row (all defaults) */
export function captionWords(id: string, family: string): CaptionWords {
  return (
    CAPTION_WORDS.find((w) => w.key === id) ??
    CAPTION_WORDS.find((w) => w.key === family) ?? { key: '' }
  );
}

/** The parts of a worded caption ({} in the wording = group + 1), the subject in its colour */
export function worded(
  wording: Wording,
  subject: string,
  colour: string | undefined,
  group = 0,
): Caption {
  const fill = (text: string): string => text.replace('{}', String(group + 1));
  const parts: Caption = [];
  if (wording.before) parts.push({ text: fill(wording.before) });
  parts.push(colour ? { text: subject, colour } : { text: subject });
  if (wording.after) parts.push({ text: fill(wording.after) });
  return parts;
}

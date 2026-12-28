// Lets the code of the client (tests/test_play.cpp) play whole battles against the engine of a Dogfield checkout:
//   npx tsx <this file> <Dogfield> <seeds, like 1-60> <command that starts test_play...>
import { spawn } from 'node:child_process';
import { createInterface } from 'node:readline';
import { pathToFileURL } from 'node:url';
import { resolve } from 'node:path';

const [root, list, ...run] = process.argv.slice(2);
const [first, last = first] = list.split('-').map(Number);
const load = (path) => import(pathToFileURL(resolve(root, path)).href);
const { Battle, startBattle } = await load('server/battle/battle.ts');
const { Random } = await load('server/random.ts');
const { roomFor } = await load('server/http/hidden-hands.ts');
const mods = { variant: () => ({ BattleClass: Battle }) };

/** Rare cards, devils and phenomena come as often as others. */
class EvenRandom extends Random {
  pick(label, values, weight) { return super.pick(label, values, (value) => !weight || weight(value) > 0 ? 1 : 0); }
}

const client = spawn(run[0], run.slice(1), { stdio: ['pipe', 'pipe', 'inherit'] });
const lines = createInterface({ input: client.stdout })[Symbol.asyncIterator]();
client.on('exit', (code) => { if (!isDone) { console.log(`THE CLIENT CRASHED (${code}) in battle ${current}`); process.exit(1); } });
let isDone = false, current = 0, turns = 0, unfinished = 0, problems = 0;
const kinds = new Set(), played = new Set();
const send = (message) => client.stdin.write(JSON.stringify(message) + '\n');
const report = (text) => { if (++problems <= 30) console.log(text); };

for (current = first; current <= last; current++) {
  const seed = current, random = new (seed % 2 ? EvenRandom : Random)(seed);
  const count = (seed % 8) + 2, teams = count >= 4 && seed % 3 === 0 ? 2 + (seed % (Math.min(4, count - 1) - 1)) : 0;
  const users = Array.from({ length: count }, (_, index) => ({ userId: `u${index}`, name: `Player ${index}`, ...(teams ? { team: (index % teams) + 1 } : {}) }));
  const game = startBattle(users, { random, tiebreakGF: [1, 20, 50, 100, null][seed % 5] });
  send({ seats: users.map(({ userId }) => userId), seed });
  const room = { users: users.map(({ userId }) => ({ id: userId })) };
  let latest = '';
  for (let turn = 0; ; turn++) {
    const events = game.events.map(({ action }) => action);
    for (const event of events) kinds.add(event);
    const states = users.map(({ userId }) => JSON.parse(JSON.stringify(roomFor(userId, { ...room, game }, 'private', mods).game)));
    send({ states, mustAnswer: true });
    const line = await lines.next();
    if (line.done) break;
    const answer = JSON.parse(line.value);
    const where = `battle ${seed} turn ${turn} (${count} players${teams ? `, ${teams} teams` : ''}) after ${latest}${events.join(' ')}`;
    for (const problem of answer.problems) report(`${where}: ${problem}`);
    if (game.isOver) break;
    if (turn >= 500) { unfinished++; break; }
    const battle = new Battle(game, random), expected = game.players.find(({ id }) => id === battle.expectedCommandPlayerId);
    const userId = users[answer.by]?.userId;
    if (!answer.command) { report(`${where}: nobody answers, but ${expected?.userId} should (${JSON.stringify(answer)})`); break; }
    if (expected.userId !== userId) { report(`${where}: ${userId} answers instead of ${expected.userId}`); break; }
    for (const { id, modelId } of expected.items ?? []) if (answer.command.itemIds?.includes(id)) played.add(modelId);
    latest = `${userId} played ${answer.chosen || 'nothing'} (G.F. ${answer.gf} of ${answer.limit}, server ${game.gf} of ${game.tiebreakGF}) `;
    const before = structuredClone(game);
    try {
      battle.submit(userId, answer.command, true);
    } catch (error) {
      report(`${where}: THE SERVER REFUSES ${JSON.stringify(answer.command)} = ${answer.chosen} in phase ${answer.phase} with hand ${JSON.stringify(answer.hand)}, mp ${expected.mp}, curses ${expected.curses}, attack ${JSON.stringify(before.attacks?.[0])}: ${String(error.stack).split('\n').slice(0, 4).join(' | ')}`);
      break;
    }
    turns++;
  }
}
isDone = true;
client.stdin.end();
console.log(`${last - first + 1} battles, ${turns} commands, ${played.size} kinds of cards played, ${kinds.size} kinds of events, ${unfinished} stopped after 500 turns, ${problems} problems`);
process.exit(problems ? 1 : 0);

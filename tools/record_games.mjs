// Records whole battles between bots, for tests/test_replay.cpp. Needs a Dogfield checkout with its packages:
//   npx tsx <this file> <Dogfield> <output.json> <seeds, like 1-60 or 4,8>
import { writeFileSync } from 'node:fs';
import { pathToFileURL } from 'node:url';
import { resolve } from 'node:path';

const [root, output, list] = process.argv.slice(2);
const seeds = list.split(',').flatMap((part) => {
  const [first, last = first] = part.split('-').map(Number);
  return Array.from({ length: last - first + 1 }, (_, index) => first + index);
});
const load = (path) => import(pathToFileURL(resolve(root, path)).href);
const { Battle, startBattle } = await load('server/battle/battle.ts');
const { Random } = await load('server/random.ts');

const games = [];
for (const seed of seeds) {
  const random = new Random(seed);
  const count = (seed % 7) + 2, hasTeams = count >= 4 && seed % 3 === 0;
  const users = Array.from({ length: count }, (_, index) => ({
    userId: `bot${index}`, name: `Player ${index}`, ...(hasTeams ? { team: (index % 2) + 1 } : {}),
  }));
  const game = startBattle(users, { random, tiebreakGF: seed % 2 ? 1 : 50 });
  const snapshots = [structuredClone(game)];
  while (!game.isOver && snapshots.length < 400) {
    // Bots choose the commands of people, because only those are told about their new cards.
    const guess = structuredClone(game);
    for (const player of guess.players) player.isBot = true;
    const { player, command } = new Battle(guess, random).botCommand();
    // The server plays the turns of confused people itself.
    new Battle(game, random).submit(player.userId, command, true);
    snapshots.push({ ...structuredClone(game), by: player.id, command });
  }
  games.push({ seed, snapshots });
}
writeFileSync(output, JSON.stringify(games));
console.log(games.length, 'games', games.reduce((sum, game) => sum + game.snapshots.length, 0), 'updates');

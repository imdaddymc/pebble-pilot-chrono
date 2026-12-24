# Brew Ring

A coffee timer for Pebble Round 2. Pick how you're brewing and the roast. The watch gives you the
coffee, water, ratio, temperature and grind, then times every pour and wait with a buzz at each step.
It works without the phone.

On the Pebble store: https://apps.repebble.com/872fbbb33f694985aa72c7e5

## Screens and buttons

| Screen | Up / Down | Select | Hold Select | Back |
| --- | --- | --- | --- | --- |
| Methods | Scroll | Choose | | Exit |
| Roast | Scroll | Choose | | Methods |
| Recipe | More / less coffee (water follows) | Start | Standard, stronger, milder | Roast |
| Timer | Back a step / next step | Pause | End the brew | Methods, brew keeps going |
| Espresso shot | | Stop the shot | End | Methods, shot keeps going |

- The ring is the whole brew: blue arcs are pours, amber arcs are everything else.
- A long buzz means pour, a double buzz means do something, a short buzz means wait. A light tick
  comes 3 seconds before each step (can be turned off).
- The amount, strength and roast are remembered for each method.
- If you close the app during a brew, the watch opens it again at the next step. An espresso shot
  is dropped if you close the app.
- Cold brew runs beside any other brew, so a morning V60 doesn't end last night's steep.
- Drain times depend on grind and amount, so press Down when the water has run through.

## Recipes

All of them are in `src/c/recipes.h`. The step timings follow published recipes:

| Method | Light | Medium | Dark | Steps from |
| --- | --- | --- | --- | --- |
| V60 | 1:17, 96°C | 1:16, 94°C | 1:15, 90°C | [James Hoffmann](https://www.hario-usa.com/blogs/recipes-and-more-from-friends/james-hoffmann-uitimate-v60-technique) |
| Chemex | 1:16, 96°C | 1:15, 94°C | 1:14.5, 92°C | [Blue Bottle](https://bluebottlecoffee.com/brew-guides/chemex) |
| AeroPress | 1:18, 99°C | 1:16.5, 92°C | 1:15, 87°C | [James Hoffmann](https://aeroprecipe.com/recipes/james-hoffmann-aeropress-recipe) |
| French Press | 1:15, 96°C | 1:16, 94°C | 1:17, 92°C | [Wildkaffee](https://wild-kaffee.com/en/blogs/news/french-press-the-optimal-brew-ratio), [Seattle Coffee Gear](https://www.seattlecoffeegear.com/blogs/learning-center/how-to-dial-in-french-press) |
| Clever Dripper | 1:17, 96°C | 1:16.5, 94°C | 1:16, 90°C | [James Hoffmann](https://gist.github.com/fluency03/eb48aa3da3b7df0fd7ff160d38049857) |
| Espresso | 1:2.4, 95°C, 28-35 s | 1:2, 93°C, 25-30 s | 1:1.8, 92°C, 22-28 s | [Complete Home Barista](https://completehomebarista.com/faqs/brewing-methods/espresso-technique/adjust-for-different-roast-levels/) |
| Moka Pot | 1:8 | 1:8.5 | 1:9 | [The Coffee Locator](https://thecoffeelocator.com/guide/how-to-use-moka-pot/) |
| Cold Brew | 1:8, 18 h | 1:8, 16 h | 1:8, 12 h | [Coffee Explorer](https://mycoffeeexplorer.com/reference/cold-brew-ratios), [Wirsh](https://mywirsh.com/blogs/coffee-facts/cold-brew-steep-time-how-long-to-brew-perfect-coffee) |

Pour-over ratios and temperatures by roast lean on [Home Espresso Lab](https://homeespressolab.com/guides/pour-over-technique/).
Most of the published recipes cover one roast. Where a source has no figure for a roast (Chemex,
Clever and Moka Pot ratios, shorter dark-roast times), the number is our own adjustment in the usual
direction: darker coffee gives up its flavour faster, so it gets cooler water and less time.

## Settings

Celsius or Fahrenheit, the 3-second tick, and light, dark or auto colours (dark by default).

## Build and tests

```
gcc -Wall -I src/c tools/test_recipes.c -o /tmp/test_recipes && /tmp/test_recipes
pebble build
```

CI (`.github/workflows/brew-ring.yml`) checks every recipe at every dose and strength, photographs
every screen from a demo build (`DEMO=1 pebble build`), runs the real app with its buttons
(`tools/real_run.sh`), and puts the .pbw and pictures on the `build-output` branch under `brew-ring/`.

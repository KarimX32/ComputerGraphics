# Assets that need your Sketchfab login

I've already downloaded everything that is free without a login:

- **Characters and motion capture:** Microsoft Rocketbox (MIT licence).
- **Trees, plants, rocks, props and furniture:** Poly Haven (CC0).
- **Shark, fish, seagull and aerobatic plane:** BabylonJS samples.

The vehicles below are only good quality on Sketchfab, which needs a free account to download.

## How to download each one (about 1 minute each)
1. Open the search link and sign in.
2. In **Filters → License**, choose **CC Attribution** or **CC0**. Prefer models marked
   *realistic*, with roughly 20k–200k triangles.
3. Open a model, click **Download 3D Model**, and pick **glTF**. Don't pick "Original" or USDZ.
4. Unzip it into `SecondGame/assets/_incoming/<name>/`, using the names below.
5. Paste the model page URL into `assets/_incoming/<name>/source.txt`. I need it for the credits.

| Folder name | What | Search |
|---|---|---|
| `truck` | Pickup truck (Ford F-250 / Ram / Silverado style) | https://sketchfab.com/search?features=downloadable&q=pickup+truck&type=models |
| `trailer` | Boat trailer | https://sketchfab.com/search?features=downloadable&q=boat+trailer&type=models |
| `boat` | Small motorboat / centre-console fishing boat | https://sketchfab.com/search?features=downloadable&q=center+console+boat&type=models |
| `plane` | Cessna 172 or a similar small single-prop plane | https://sketchfab.com/search?features=downloadable&q=cessna+172&type=models |
| `car_sedan` | Ordinary sedan | https://sketchfab.com/search?features=downloadable&q=sedan&type=models |
| `car_suv` | SUV | https://sketchfab.com/search?features=downloadable&q=suv&type=models |
| `car_hatch` | Hatchback / compact | https://sketchfab.com/search?features=downloadable&q=hatchback&type=models |
| `car_van` | Minivan or delivery van | https://sketchfab.com/search?features=downloadable&q=minivan&type=models |
| `police` | Police car | https://sketchfab.com/search?features=downloadable&q=police+car&type=models |
| `palm` | 1–3 palm trees (coconut palm) | https://sketchfab.com/search?features=downloadable&q=palm+tree&type=models |

A colour variety of each car is fine: I recolour the paint in code, so one model gives many
different cars. Once a folder lands in `_incoming`, tell me and I'll bake it in.

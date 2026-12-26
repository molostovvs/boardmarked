# The maps of the scene `globe`

`make_maps.py` makes `earth.jpg`, `lights.png` and `glow.png` of `scenes/globe` from public data. It needs Python with
NumPy, SciPy and Pillow. Save these files in one directory, outside of the repository:

| File | Source |
|---|---|
| `night.png` | [NASA Black Marble 2016](https://svs.gsfc.nasa.gov/30876), `BlackMarble_2016_global_7km.png` |
| `weather.jpg` | NASA Worldview, VIIRS on Suomi NPP, corrected reflectance of 15 July 2019, link below |
| `cold.jpg` | the same day, brightness temperature of band I5, link below |
| `land.geojson`, `lakes.geojson` | [Natural Earth 1:50m](https://github.com/nvkelso/natural-earth-vector/tree/master/geojson), `ne_50m_land.geojson` and `ne_50m_lakes.geojson` |
| `relief.tif` | [Natural Earth shaded relief](https://naciscdn.org/naturalearth/50m/raster/SR_50M.zip), `SR_50M.tif` |

```
https://wvs.earthdata.nasa.gov/api/v1/snapshot?REQUEST=GetSnapshot&CRS=EPSG:4326&BBOX=-90,-180,90,180&WIDTH=4096&HEIGHT=2048&FORMAT=image/jpeg&TIME=2019-07-15&LAYERS=VIIRS_SNPP_CorrectedReflectance_TrueColor
https://wvs.earthdata.nasa.gov/api/v1/snapshot?REQUEST=GetSnapshot&CRS=EPSG:4326&BBOX=-90,-180,90,180&WIDTH=4096&HEIGHT=2048&FORMAT=image/jpeg&TIME=2019-07-15&LAYERS=VIIRS_SNPP_Brightness_Temp_BandI5_Day
```

Then run `python3 -I tools/scene-data/globe/make_maps.py DOWNLOADS scenes/globe`.

- `earth.jpg`: red is the distance to the nearest coast, from -3 to 3 degrees, green is the land, blue the clouds.
- `lights.png`: the root of the light of the cities. Red, green, blue and alpha are the four quarters of the Earth from
  west to east, each with 8 more columns on both sides.
- `glow.png`: the same light, blurred.

All maps go from 24 degrees south to 86 degrees north.

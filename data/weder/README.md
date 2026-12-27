# The records behind Weder

Four files from the Met Office Hadley Centre, as they were fetched on
27 December 2026 and unchanged:

| File | What | From | To |
|---|---|---|---|
| `meantemp_daily_totals.txt` | Central England Temperature (HadCET), the mean of each day, degrees C | 1 January 1772 | 25 December 2026 |
| `mintemp_daily_totals.txt` | HadCET, the lowest of each day | 1 January 1878 | 25 December 2026 |
| `maxtemp_daily_totals.txt` | HadCET, the highest of each day | 1 January 1878 | 25 December 2026 |
| `HadEWP_daily_totals.txt` | England and Wales Precipitation (HadUKP), each day's total, mm | 1 January 1931 | 24 December 2026 |

Fetched from https://www.metoffice.gov.uk/hadobs/hadcet/data/download.html
and https://www.metoffice.gov.uk/hadobs/hadukp/data/download.html. The
last days of each file were provisional when fetched.

## Whose they are, and on what terms

Contains Met Office data, Crown copyright. The Met Office's pages say that
the HadCET and HadUKP datasets "are freely available for use under Open
Government License", and ask that the source be acknowledged:
www.metoffice.gov.uk/hadobs. The licence itself:
https://www.nationalarchives.gov.uk/doc/open-government-licence/

The papers the Met Office asks to be cited:

- Parker, D.E., T.P. Legg and C.K. Folland, 1992: A new daily Central
  England Temperature series, 1772-1991. Int. J. Clim., 12, 317-342.
- Legg et al., 2025: An update to the Central England Temperature
  series, HadCET v2.1. Geoscience Data Journal, doi:10.1002/gdj3.284.
- Alexander, L.V. and P.D. Jones, 2001: Updated precipitation series for
  the U.K. and discussion of recent extremes. Atmospheric Science
  Letters, doi:10.1006/asle.2001.0025.

These files are not under the plugin's own licence. The rest of the
repository is GPL-3.0-or-later; these are the Met Office's, on the terms
above.

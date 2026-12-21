// The app's abbreviations for fit.h.
#pragma once

// Common short forms, tried in order only when a line doesn't fit. ("Station" -> "Stn" and
// "St W" already happen on the phone for every name.)
static const FitAbbr FIT_WORDS[] = {
  { "Vaughan Metropolitan Centre", "VMC", 0 }, { "Station", "Stn", 0 }, { "Street", "St", 0 },
  { "Avenue", "Ave", 0 }, { "Road", "Rd", 0 }, { "Boulevard", "Blvd", 0 }, { "Drive", "Dr", 0 },
  { "Crescent", "Cres", 0 }, { "Court", "Crt", 0 }, { "Parkway", "Pkwy", 0 }, { "Highway", "Hwy", 0 },
  { "Square", "Sq", 0 }, { "Centre", "Ctr", 0 }, { "Heights", "Hts", 0 },
  { "Northbound", "NB", 0 }, { "Southbound", "SB", 0 }, { "Eastbound", "EB", 0 }, { "Westbound", "WB", 0 },
  { "East", "E", 1 }, { "West", "W", 1 }, { "North", "N", 1 }, { "South", "S", 1 },
  { "Line ", "L", 0 }, { " min", "m", 0 },
  { NULL, NULL, 0 }
};

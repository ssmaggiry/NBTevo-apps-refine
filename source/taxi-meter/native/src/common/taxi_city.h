#ifndef TAXI_CITY_H
#define TAXI_CITY_H
/* v1.9.0: the city a position is in, for the out-of-city surcharge. The map (taxi_city.bin, about 250 KB, made by
 * tools/make_city.py from the government's boundaries) is part of the plugin: the USB updates up to v1.8.7 refuse a
 * package with a file they do not know. */
#ifdef __cplusplus
extern "C" {
#endif

/* lat, lon in millionths of a degree. A number of its own for every 시 / 군, all of Seoul one; 0: at sea, abroad. */
int taxi_city_at(int lat, int lon);
/* The HMI's navigation.GPSPosition: {"GPSPosition":{"latitude":37.1,"longitude":127.0,"altitude":12}} in 16-bit
 * characters. 1: both there. */
int taxi_cds_position(const unsigned short *s, int *lat, int *lon);

#ifdef __cplusplus
}
#endif
#endif

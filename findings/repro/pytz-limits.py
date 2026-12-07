# pytz 2026.6 (OLSEN_VERSION 2026f): table-only implementation.
import datetime, pytz
ny = pytz.timezone('America/New_York')
u = lambda t: datetime.datetime.fromtimestamp(t, ny).utcoffset().total_seconds()
print(u(4118097600))    # 2100-07-01T12:00Z: expected -14400 (EDT, TZ-string rule), got -18000  (no DST after 2037)
print(u(-2717650800))   # 1883-11-18T17:00Z: expected -18000 (EST), got -17760 (LMT, rounded to minutes; data before 1901-12-13 lost)

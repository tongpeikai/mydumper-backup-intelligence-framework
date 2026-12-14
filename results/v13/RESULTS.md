# v1.3.0 final acceptance

Environment: isolated MySQL 8.0.46, port 13317, source database audit_src.
The source dataset contains 300100 rows across the parent/child tables.

| workers | dump seconds | restore seconds | verified rows | logical data SHA-256 |
|---:|---:|---:|---:|---|
| 2 | 0.119570 | 1.021056 | 300100 | 7e7f223a4fd8dec1615c66043a7e0d6c985ef258e970177e30754880ba57f770 |
| 4 | 0.115100 | 0.956951 | 300100 | 7e7f223a4fd8dec1615c66043a7e0d6c985ef258e970177e30754880ba57f770 |
| 8 | 0.165374 | 0.898834 | 300100 | 7e7f223a4fd8dec1615c66043a7e0d6c985ef258e970177e30754880ba57f770 |

The baseline timing file is baseline_timing.csv. The final acceptance script computes
row counts and logical dump hashes with MySQL tools and aborts on mismatch.
No claim is made for worker utilisation or P95/P99 wait time where no production
telemetry was emitted.


# 3d_printer_dedicated_ip_client

A simple text based app for accessing and give command to a 3d printer connected to my ESP serial terminal over IP.

## How to build
```
make -j $(nproc)
```

## How to use
```
./printer_face <target ip>[ port]
```

## What now?
There is an in-app manual to help you.
The app will pass through all the G code and M code command directly to the printer.


Have fun~
perhaps...
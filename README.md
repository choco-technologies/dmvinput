# dmvinput

A virtual input device for dmod: a keyboard that has no keys of its own. Key events **written** to its node come out of it to everything that
**reads** the node - `inputd`, libinput, dmview - exactly as the events of a hardware keyboard do (a chip driver such as `dmtca8418`).

It is what the on-screen keyboard (`choco-technologies/keyboard`) types into, and what anything else without a keyboard of its own can use: a
remote keyboard over the network or Bluetooth, a test that wants to press keys from the console.

- [Architecture](docs/architecture.md)
- [Configuration of a device](docs/configuration.md)
- [API of the hub](docs/api-reference.md)

```ini
[vkbd0]
driver_name=dmvinput
friends_group=display
name=screen
```

## Build and test

```bash
cmake -S . -B build -DDMOD_BUILD_TOOLS=ON && cmake --build build && (cd build && ctest --output-on-failure)
```

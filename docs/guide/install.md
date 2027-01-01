# Install it

GstPipeStudio runs on Ubuntu 22.04, 24.04 and 26.04, on ordinary PCs (x86_64) and on ARM (aarch64). An NVIDIA Jetson is an ARM
computer too; nobody has told us yet how it goes there, so [yours may be the first report](https://github.com/GstPipeline/GstPipeStudio/issues/new/choose).

## The package

One file, the same for every one of these Ubuntus:

| Your computer | Download |
|---|---|
| PC (Intel or AMD) | [GstPipeStudio-x86_64.deb](https://github.com/GstPipeline/GstPipeStudio/releases/latest/download/GstPipeStudio-x86_64.deb) |
| ARM | [GstPipeStudio-aarch64.deb](https://github.com/GstPipeline/GstPipeStudio/releases/latest/download/GstPipeStudio-aarch64.deb) |

Not sure which? `uname -m` tells. Then, in the folder the file is in:

```sh
sudo apt install ./GstPipeStudio-x86_64.deb
gstpipestudio
```

You would rather click? On Ubuntu 24.04 and newer, open the file with **App Center** and press **Install**. GstPipeStudio is then among
your apps.

This guide is about version 1.2. An older package lacks most of the commands in it; the release's page says which version it has.

`apt` brings GStreamer and its usual elements with it. The program itself carries the Qt it needs, so nothing else changes on your computer.
A compiler is needed only to make elements and libraries of your own; `gps-doctor check` gives you the command for it.

> apt may say *Download is performed unsandboxed as root*. That is a note, not an error: it could not hand the file in your home folder to
> its own helper, and read it itself.

## Is everything there?

```sh
gps-doctor check
```

It says whether pipelines can play here, what is missing, and the command that installs it.

## The examples

Pipelines for cameras, files and the network come with the program. In the window: **Help > Open an Example**. For the terminal, take a copy
of them into the folder you are in, where you can also change them:

```sh
cp -r /usr/share/gstpipestudio/examples .
gps-check examples/four-in-one.conf
```

The commands in this guide play them from there. `gps-edit examples` says what each one does and which parameters it takes.

## Take it off again

```sh
sudo apt remove gstpipestudio
```

Your pipelines stay where you saved them. Your own elements, templates and settings are in `~/.local/share/GstPipeStudio`,
`~/.local/state/GstPipeStudio` and `~/.config/GstPipeStudio`; delete these folders if you do not want them any more.

## Without installing

- The [viewer](https://gstpipeline.github.io/GstPipeStudio/view/) shows a pipeline in your browser. It cannot play one.
- To build it yourself, see [Working on GstPipeStudio](../development/README.md). The command line programs need no Qt and are built in
  a few minutes.

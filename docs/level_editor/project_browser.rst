.. meta::
    :description: Browse, search and organize game assets in Crown's Project Browser.

===============
Project Browser
===============

Use the Project Browser to view and manage the files and resources in your
project. From here, you can create, import, and open resources, organize them,
and pin favorites for quick access.

.. figure:: images/project_browser.png
   :align: center

   The Project Browser showing folders and resources.

Overview
========

By default the Project Browser is split into two panes. The top pane shows a
tree view of the project folders. The bottom pane, called the Folder View,
displays the contents of the currently selected folder.

If you prefer a single unified view that shows files and folders together,
click the small tree icon at the top-right to toggle the layout mode:

.. figure:: images/project_browser_tree_view.svg
   :align: center

   The layout toggle in the Project Browser.

Folder View
===========

The Folder View displays the resources in the selected folder. Use the button in
its upper-right corner to switch between icon and compact list views:

.. figure:: images/project_browser_icon_list_view.svg
   :align: center

   Switching between icon and list views in the Folder View.

Resources such as units, materials, textures and other graphical content use
thumbnails that show how they will appear at runtime. Other resource types
use a simple icon.

.. figure:: images/project_browser_thumbnails.png
   :align: center

   Thumbnail previews for graphical resources in the Project Browser.

Thumbnails generated in Crown are saved in a dedicated OS location so they can
be used by other programs such as the file manager.

Files visibility
================

To keep the Project Browser uncluttered, the UI normally hides auxiliary files
and shows resources as a single item with trimmed extension. For example, a
texture resource on disk consists of the original image file plus a generated
``.texture`` resource file; the browser shows them as one combined
``.texture`` item. Similar grouping applies to other resource types.

When you need to inspect the actual files on disk use the button immediately
to the right of the Search Bar to toggle visibility options:

.. figure:: images/project_browser_sorting_filtering.svg
   :align: center

   The visibility and sorting controls in the Project Browser.

With the same popup you can also control how the items should be sorted.

Searching
=========

The Project Browser offers fast project-wise searching based on keywords.
Start typing in the Search Bar and matching results appear as you type. Press
``Escape`` to exit search mode. The Search Bar position may move depending on
the current view mode (icon view or tree view), but the search behavior
remains the same.

Search context
--------------

By default the search covers the project itself (i.e. the main source dir). If
your project includes mapped source directories, those are excluded from
search results unless you enable them explicitly by checking ``Show mapped
dirs`` in the :ref:`visibility controls <Files Visibility>`.

Navigating history
==================

Use the ``Go Back`` and ``Go Forward`` buttons in the navigation bar to move
through the folder history of the Project Browser. If your mouse has dedicated
``Back`` and ``Forward`` buttons, they can also be used to speed up navigation
while the pointer is over the Project Browser.
